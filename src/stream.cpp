#include "settings.hpp"
#include <QProcess>
#include <QJsonArray>
#include "graphics.hpp"
#include "wl/copy.h"
#include "wl/layout.h"
#include <QChronoTimer>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSocketNotifier>
#include <QTimer>
#include <cmath>
#include <cstdio>
#include <map>
#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
#include <spa/param/buffers.h>
#include <spa/param/video/format-utils.h>
#include <sys/file.h>
#include <sys/prctl.h>

struct Monitor {
  wl_output *output = nullptr;
  zxdg_output_v1 *layout = nullptr;
  int transform = 0;
  QString name;
  QRect rect;
};

static QPointF direction(QRect a, QRect b) {
  QPointF delta = b.center() - a.center();
  if (std::abs(delta.y()) < .36 * std::min(a.height(), b.height()))
    delta.setY(0);
  if (std::abs(delta.x()) < .36 * std::min(a.width(), b.width()))
    delta.setX(0);
  delta.setX(delta.x() / std::max(1., (a.width() + b.width()) * .5));
  delta.setY(delta.y() / std::max(1., (a.height() + b.height()) * .5));
  double d = std::max(std::abs(delta.x()), std::abs(delta.y()));
  return d > 0 ? delta / d : QPointF(1, 0);
}

class Stream {
public:
  Graphics gl;
  wl_display *display = nullptr;
  wl_shm *shm = nullptr;
  zwp_linux_dmabuf_v1 *dma = nullptr;
  zxdg_output_manager_v1 *layout = nullptr;
  zwlr_screencopy_manager_v1 *capture = nullptr;
  zwlr_screencopy_frame_v1 *frame = nullptr;
  std::map<unsigned, Monitor> monitors;
  unsigned wanted = 0, observed = 0, shown = 0;
  QRect shownRect;
  QPoint cursor;
  bool cursorKnown = false, preview = false, embed = true, crop = false,
       animate = true, mouse = true, streaming = false, ready = false;
  int width = 1920, height = 1080, fps = 60, duration = 250, delay = 0;
  int cw = 0, ch = 0, stride = 0;
  uint32_t flags = 0, fmt = 0, dfmt = 0;
  qint64 changed = 0, started = 0, retry = 0, transition = 0;
  int length = 0;
  QPointF travel;
  QElapsedTimer time;
  QLocalSocket query;
  QString hypr = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" +
                 qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") +
                 "/.socket.sock";
  QString settings = QDir::homePath() + "/.config/smartdisplay/config";
  QDateTime modified, controlsModified;
  QString controls = QDir::homePath() + "/.local/state/smartdisplay/controls";
  QChronoTimer tick;
  QTimer pollCursor, config;
  QByteArray pixels, commands;
  QString masked;
  QRectF rect;
  pw_main_loop *loop = nullptr;
  pw_stream *output = nullptr;
  bool published = false, dirty = false, animating = false;
  uint64_t counter = 0, revision = 0;
  std::map<pw_buffer *, uint64_t> cache;

  QJsonArray startCommands;
  void runCommands() {
    for (const auto &item : startCommands) {
      const QString command = item.toString().trimmed();
      if (command.isEmpty() || command.startsWith('#')) continue;
      QProcess proc;
      auto env = QProcessEnvironment::systemEnvironment();
      env.insert("PATH", QDir::homePath() + "/.local/bin:" + env.value("PATH"));
      proc.setProcessEnvironment(env);
      proc.setProgram("/bin/sh");
      proc.setArguments({"-c", command});
      proc.setStandardInputFile(QProcess::nullDevice());
      proc.setStandardOutputFile(QProcess::nullDevice());
      proc.setStandardErrorFile(QProcess::nullDevice());
      proc.setWorkingDirectory(QDir::homePath());
      proc.startDetached();
    }
    startCommands = {};
  }
  void readSettings(bool initial = false) {
    const auto date = QFileInfo(settings).lastModified();
    const auto changed = QFileInfo(controls).lastModified();
    if (!initial && date == modified && changed == controlsModified)
      return;
    Settings cfg;
    if (!cfg.load(settings.toStdString())) return;
    modified = date;
    Settings state;
    state.load(controls.toStdString());
    controlsModified = changed;
    auto &s = cfg.values["quality"];
    auto number = [](const std::string &value, int fallback = 0) {
      bool ok;
      int n = QString::fromStdString(value).toInt(&ok);
      return ok ? n : fallback;
    };
    auto flag = [](const std::string &v, bool fallback) {
      return v.empty() ? fallback : v=="1" || v=="true";
    };
    if (initial) {
      QString mode = QString::fromStdString(s["size"]);
      const auto parts = mode.split('x');
      if (parts.size() == 2) {
        int x = parts[0].toInt(), y = parts[1].toInt();
        if (x >= 320 && y >= 180 && x <= 4096 && y <= 4096 &&
            x*y <= 4096*2160 && !(x%2 || y%2)) {
          width = x;
          height = y;
        }
      }
      if (!preview)
        for (const auto &cmd : cfg.commands)
          startCommands.append(QString::fromStdString(cmd));
      fps = std::clamp(number(s["fps"], 60), 15, 120);
    }
    crop = flag(s["crop"], false);
    auto &effects = state.values["effects"];
    gl.blur = std::clamp(number(effects["blur"]), 0, 100);
    gl.pixelate = std::clamp(number(effects["pixelate"]), 0, 100);
    gl.style = std::max(0, int(QStringList{"gaussian","motion","radial","box"}
                                  .indexOf(QString::fromStdString(effects["style"]))));
    auto &animation = cfg.values["animation"];
    const auto mode = QString::fromStdString(animation["transition"]);
    gl.transition = std::max(0, int(QStringList{"slide","fade","wipe"}.indexOf(mode)));
    animate = flag(animation["animate"], true) && mode != "none";
    duration = std::clamp(number(animation["duration"], 250), 0, 1000);
    delay = std::clamp(number(animation["delay"], 0), 0, 1000);
    mouse = embed;
    if (!initial) {
      cancel();
      refresh = true;
    }
  }
  bool refresh = true;
  void setupLayout(Monitor &m) {
    if (!layout || m.layout)
      return;
    m.layout = zxdg_output_manager_v1_get_xdg_output(layout, m.output);
    static const zxdg_output_v1_listener l{
        [](void *p, auto *, int x, int y) {
          ((Monitor *)p)->rect.moveTo(x, y);
        },
        [](void *p, auto *, int x, int y) {
          ((Monitor *)p)->rect.setSize({x, y});
        },
        [](void *, auto *) {},
        [](void *p, auto *, const char *n) { ((Monitor *)p)->name = n; },
        [](void *, auto *, const char *) {}};
    zxdg_output_v1_add_listener(m.layout, &l, &m);
  }
  void registry(wl_registry *r, unsigned id, const char *name,
                unsigned version) {
    QByteArray key(name);
    if (key == "wl_output") {
      auto &m = monitors[id];
      m.output = (wl_output *)wl_registry_bind(r, id, &wl_output_interface,
                                               std::min(3u, version));
      static const wl_output_listener properties{
          [](void *p, auto *, int32_t, int32_t, int32_t, int32_t, int32_t,
             const char *, const char *,
             int32_t t) { ((Monitor *)p)->transform = t; },
          [](void *, auto *, uint32_t, int32_t, int32_t, int32_t) {},
          [](void *, auto *) {}, [](void *, auto *, int32_t) {}};
      wl_output_add_listener(m.output, &properties, &m);
      setupLayout(m);
    } else if (key == "zxdg_output_manager_v1") {
      layout = (zxdg_output_manager_v1 *)wl_registry_bind(
          r, id, &zxdg_output_manager_v1_interface, std::min(version, 3u));
      for (auto &[i, m] : monitors)
        setupLayout(m);
    } else if (key == "wl_shm")
      shm = (wl_shm *)wl_registry_bind(r, id, &wl_shm_interface, 1);
    else if (key == "zwp_linux_dmabuf_v1" && version >= 3)
      dma = (zwp_linux_dmabuf_v1 *)wl_registry_bind(
          r, id, &zwp_linux_dmabuf_v1_interface, 3);
    else if (key == "zwlr_screencopy_manager_v1" && version >= 3)
      capture = (zwlr_screencopy_manager_v1 *)wl_registry_bind(
          r, id, &zwlr_screencopy_manager_v1_interface, 3);
  }
  void remove(unsigned id) {
    if (!monitors.contains(id))
      return;
    if (wanted == id) {
      cancel();
      wanted = 0;
    }
    if (observed == id)
      observed = 0;
    if (shown == id)
      shown = 0;
    auto &m = monitors[id];
    if (m.layout)
      zxdg_output_v1_destroy(m.layout);
    wl_output_release(m.output);
    monitors.erase(id);
  }
  void cancel() {
    if (frame) {
      zwlr_screencopy_frame_v1_destroy(frame);
      frame = nullptr;
      gl.reset();
    }
  }
  void failure() {
    if (gl.bo)
      gl.dmaFailed = true;
    cancel();
    retry = time.elapsed() + 300;
  }
  void next() {
    if (!streaming || !wanted || frame || time.elapsed() < retry)
      return;
    flags = dfmt = stride = cw = ch = 0;
    frame = zwlr_screencopy_manager_v1_capture_output(
        capture, mouse, monitors.at(wanted).output);
    started = time.elapsed();
    static const zwlr_screencopy_frame_v1_listener listen = {
        [](void *p, auto *, uint32_t f, uint32_t x, uint32_t y,
           uint32_t pitch) {
          auto s = (Stream *)p;
          s->fmt = f;
          s->cw = x;
          s->ch = y;
          s->stride = pitch;
        },
        [](void *p, auto *, uint32_t f) { ((Stream *)p)->flags = f; },
        [](void *p, auto *f, uint32_t, uint32_t, uint32_t) {
          auto s = (Stream *)p;
          zwlr_screencopy_frame_v1_destroy(f);
          s->frame = nullptr;
          s->arrived();
        },
        [](void *p, auto *) { ((Stream *)p)->failure(); },
        [](void *, auto *, uint32_t, uint32_t, uint32_t, uint32_t) {},
        [](void *p, auto *, uint32_t f, uint32_t x, uint32_t y) {
          auto s = (Stream *)p;
          s->dfmt = f;
          s->cw = x;
          s->ch = y;
        },
        [](void *p, auto *f) {
          auto s = (Stream *)p;
          if (!s->gl.prepare(s->display, s->shm, s->dma, s->cw, s->ch,
                             s->stride, s->fmt, s->dfmt)) {
            s->failure();
            return;
          }
          if (s->refresh || !s->ready || s->shown != s->wanted)
            zwlr_screencopy_frame_v1_copy(f, s->gl.buffer);
          else
            zwlr_screencopy_frame_v1_copy_with_damage(f, s->gl.buffer);
          s->refresh = false;
        }};
    zwlr_screencopy_frame_v1_add_listener(frame, &listen, this);
    wl_display_flush(display);
  }
  void arrived() {
    auto &m = monitors.at(wanted);
    if (shown != wanted) {
      travel = direction(monitors.contains(shown) ? monitors.at(shown).rect
                                                  : shownRect,
                         m.rect);
      length = ready && animate ? duration : 0;
      gl.oldMargin = animating ? QPointF() : gl.margin;
      if (ready)
        std::swap(gl.old, gl.result);
      transition = time.elapsed();
      shown = wanted;
      qInfo("Smart Display source %s direction %.2f %.2f duration %d",
            qPrintable(m.name), travel.x(), travel.y(), length);
    }
    shownRect = m.rect;
    int rotation =
        (m.transform & 1) && (cw > ch) != (m.rect.width() > m.rect.height())
            ? m.transform
            : 0;
    gl.fit(crop, flags & 1, rotation, masked == m.name ? rect : QRectF());
    ready = dirty = true;
    render();
  }
  QString pinPath = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/smart-display.pin";
  unsigned pinned = 0;
  QString pinnedName;
  void choose() {
    if (!cursorKnown || !streaming)
      return;
    unsigned candidate = 0;
    for (auto &[id, m] : monitors)
      if (m.rect.contains(cursor) && !m.name.startsWith("HEADLESS") &&
          m.name != "Smart Display") {
        candidate = id;
        if (id == wanted)
          break;
      }
    QFile pin(pinPath);
    if (pin.open(QIODevice::ReadOnly)) {
      const QString name = QString::fromUtf8(pin.readAll()).trimmed();
      if (pinnedName != name || !monitors.contains(pinned)) {
        pinnedName = name;
        pinned = 0;
        for (auto &[id, monitor] : monitors)
          if (monitor.name == name) pinned = id;
      }
      if (monitors.contains(pinned)) candidate = pinned;
    } else {
      pinnedName.clear();
    }
    if (!candidate)
      return;
    if (observed != candidate) {
      observed = candidate;
      changed = time.elapsed();
    }
    if (wanted != candidate && (!wanted || time.elapsed() - changed >= delay)) {
      cancel();
      wanted = candidate;
      retry = 0;
      refresh = true;
      next();
    }
  }
  void render() {
    if (!ready || (!dirty && !animating))
      return;
    const double t =
        length && animate
            ? std::min(1., double(time.elapsed() - transition) / length)
            : 1.;
    animating = t < 1;
    dirty = false;
    if (t >= 1.)
      std::swap(gl.current, gl.result);
    else
      gl.compose(t, travel);
    revision++;
  }
  void update() {
    if (!streaming)
      return;
    wl_display_dispatch_pending(display);
    choose();
    if (frame && time.elapsed() - started > 2500) {
      cancel();
      refresh = true;
    }
    if (ready) {
      render();
      if (preview) {
        gl.read(pixels.data());
        if (fwrite(pixels.constData(), 1, pixels.size(), stdout) !=
            size_t(pixels.size()))
          exit(1);
        fflush(stdout);
      } else
        pw_stream_trigger_process(output);
    }
    next();
  }
  void process() {
    if (!ready)
      return;
    auto b = pw_stream_dequeue_buffer(output);
    if (!b)
      return;
    auto &d = b->buffer->datas[0];
    if (d.data && d.maxsize >= unsigned(width * height * 4)) {
      if (cache[b] != revision) {
        gl.read(d.data);
        cache[b] = revision;
      }
      d.chunk->size = width * height * 4;
      d.chunk->offset = 0;
      d.chunk->stride = width * 4;
      d.chunk->flags = 0;
      auto hdr = (spa_meta_header *)spa_buffer_find_meta_data(
          b->buffer, SPA_META_Header, sizeof(spa_meta_header));
      if (hdr) {
        hdr->pts = pw_stream_get_nsec(output);
        hdr->seq = counter++;
        hdr->flags = 0;
        hdr->dts_offset = 0;
      }
    }
    pw_stream_queue_buffer(output, b);
  }
  void active(bool enable) {
    streaming = enable;
    if (enable) {
      runCommands();
      tick.start();
      pollCursor.start(32);
      ask();
    } else {
      tick.stop();
      pollCursor.stop();
      cancel();
      gl.reset();
      ready = false;
      shown = wanted = observed = 0;
    }
  }
  void pipewire() {
    pw_init(nullptr, nullptr);
    loop = pw_main_loop_new(nullptr);
    auto l = pw_main_loop_get_loop(loop);
    pw_loop_enter(l);
    static pw_stream_events events{};
    events.version = PW_VERSION_STREAM_EVENTS;
    events.state_changed = [](void *p, auto, auto state, const char *error) {
      auto s = (Stream *)p;
      if (state == PW_STREAM_STATE_ERROR ||
          state == PW_STREAM_STATE_UNCONNECTED)
        exit(1);
      if (state == PW_STREAM_STATE_PAUSED && !s->published) {
        auto serial = pw_properties_get(pw_stream_get_properties(s->output),
                                        PW_KEY_OBJECT_SERIAL);
        printf("%u %s %d %d\n", pw_stream_get_node_id(s->output),
               serial ? serial : "0", s->width, s->height);
        fflush(stdout);
        s->published = true;
      }
      if (s->streaming != (state == PW_STREAM_STATE_STREAMING))
        s->active(state == PW_STREAM_STATE_STREAMING);
    };
    events.process = [](void *p) { ((Stream *)p)->process(); };
    events.remove_buffer = [](void *p, pw_buffer *b) {
      ((Stream *)p)->cache.erase(b);
    };
    events.param_changed = [](void *p, uint32_t id, const spa_pod *param) {
      if (id != SPA_PARAM_Format || !param)
        return;
      auto s = (Stream *)p;
      uint8_t data[1024];
      spa_pod_builder b = SPA_POD_BUILDER_INIT(data, sizeof(data));
      const spa_pod *params[2];
      params[0] = (spa_pod *)spa_pod_builder_add_object(
          &b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
          SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8),
          SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1), SPA_PARAM_BUFFERS_size,
          SPA_POD_Int(s->width * s->height * 4), SPA_PARAM_BUFFERS_stride,
          SPA_POD_Int(s->width * 4), SPA_PARAM_BUFFERS_dataType,
          SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) |
                                   (1 << SPA_DATA_MemPtr)));
      params[1] = (spa_pod *)spa_pod_builder_add_object(
          &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type,
          SPA_POD_Id(SPA_META_Header), SPA_PARAM_META_size,
          SPA_POD_Int(sizeof(spa_meta_header)));
      pw_stream_update_params(s->output, params, 2);
    };
    output = pw_stream_new_simple(
        l, "SmartDisplay",
        pw_properties_new(PW_KEY_MEDIA_CLASS, "Video/Source", PW_KEY_MEDIA_TYPE,
                          "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                          PW_KEY_MEDIA_ROLE, "Screen", PW_KEY_NODE_DESCRIPTION,
                          "SmartDisplay", nullptr),
        &events, this);
    uint8_t data[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(data, sizeof(data));
    spa_rectangle size = {(unsigned)width, (unsigned)height};
    spa_fraction rate = {(unsigned)fps, 1}, variable = {0, 1}, min = {1, 1};
    const spa_pod *param = (spa_pod *)spa_pod_builder_add_object(
        &b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType,
        SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
        SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
        SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx,
                               SPA_VIDEO_FORMAT_BGRA),
        SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&size),
        SPA_FORMAT_VIDEO_framerate,
        SPA_POD_CHOICE_RANGE_Fraction(&rate, &variable, &rate),
        SPA_FORMAT_VIDEO_maxFramerate,
        SPA_POD_CHOICE_RANGE_Fraction(&rate, &min, &rate));
    if (pw_stream_connect(output, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                          (pw_stream_flags)(PW_STREAM_FLAG_DRIVER |
                                            PW_STREAM_FLAG_MAP_BUFFERS),
                          &param, 1) < 0)
      exit(1);
    auto notify = new QSocketNotifier(pw_loop_get_fd(l), QSocketNotifier::Read);
    QObject::connect(notify, &QSocketNotifier::activated,
                     [l] { pw_loop_iterate(l, 0); });
    pw_loop_iterate(l, 0);
  }
  void ask() {
    if (query.state() != QLocalSocket::UnconnectedState) {
      if (time.elapsed() - requested < 500)
        return;
      query.abort();
    }
    requested = time.elapsed();
    query.connectToServer(hypr);
  }
  qint64 requested = 0;
  void init() {
    time.start();
    mouse = embed;
    readSettings(true);
    if (preview) {
      width = 640;
      height = 360;
      fps = std::min(fps, 30);
      pixels.resize(width * height * 4);
    }
    display = wl_display_connect(nullptr);
    if (!display)
      qFatal("No Wayland connection");
    static const wl_registry_listener reg{
        [](void *p, auto *r, unsigned i, const char *n, unsigned v) {
          ((Stream *)p)->registry(r, i, n, v);
        },
        [](void *p, auto *, unsigned id) { ((Stream *)p)->remove(id); }};
    wl_registry_add_listener(wl_display_get_registry(display), &reg, this);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);
    if (!capture || !layout)
      qFatal("Screen copy or logical layout unavailable");
    gl.init(display, width, height);
    auto notifier =
        new QSocketNotifier(wl_display_get_fd(display), QSocketNotifier::Read);
    QObject::connect(notifier, &QSocketNotifier::activated, [this] {
      if (wl_display_dispatch(display) < 0)
        exit(1);
      wl_display_flush(display);
    });
    QObject::connect(&query, &QLocalSocket::connected,
                     [this] { query.write("/cursorpos"); });
    QObject::connect(&query, &QLocalSocket::disconnected, [this] {
      const auto fields = query.readAll().trimmed().split(',');
      if (fields.size() != 2)
        return;
      bool okX = false, okY = false;
      double x = fields[0].trimmed().toDouble(&okX);
      double y = fields[1].trimmed().toDouble(&okY);
      if (okX && okY && std::isfinite(x) && std::isfinite(y)) {
        cursor = QPoint(std::floor(x), std::floor(y));
        cursorKnown = true;
        choose();
      }
    });
    QObject::connect(&pollCursor, &QTimer::timeout, [this] { ask(); });
    QObject::connect(&config, &QTimer::timeout, [this] { readSettings(); });
    config.start(280);
    tick.setTimerType(Qt::PreciseTimer);
    tick.setInterval(std::chrono::nanoseconds(1000000000 / fps));
    QObject::connect(&tick, &QChronoTimer::timeout, [this] { update(); });
    if (preview) {
      if (QCoreApplication::arguments().contains("mask")) {
        auto input = new QSocketNotifier(0, QSocketNotifier::Read);
        QObject::connect(input, &QSocketNotifier::activated, [this] {
          char buf[1024];
          int n = read(0, buf, sizeof(buf));
          if (n <= 0)
            exit(0);
          commands.append(buf, n);
          int end;
          while ((end = commands.indexOf('\n')) >= 0) {
            auto fields = commands.left(end).split(' ');
            commands.remove(0, end + 1);
            if (fields.size() == 5) {
              refresh = true;
              masked = fields[0];
              rect = {fields[1].toDouble(), fields[2].toDouble(),
                      fields[3].toDouble(), fields[4].toDouble()};
            }
          }
        });
      }
      active(true);
    } else {
      int lock = open(qPrintable(qEnvironmentVariable("XDG_RUNTIME_DIR") +
                                 "/smart-display.active"),
                      O_CREAT | O_RDWR | O_CLOEXEC, 0600);
      if (lock >= 0)
        flock(lock, LOCK_SH);
      pipewire();
    }
  }
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (qEnvironmentVariableIsSet("SMART_DEBUG"))
    qInstallMessageHandler(
        [](QtMsgType, const QMessageLogContext &, const QString &m) {
          fprintf(stderr, "%s\n", qPrintable(m));
        });
  Stream s;
  s.preview = app.arguments().contains("preview");
  s.embed = !app.arguments().contains("hidden");
  s.init();
  return app.exec();
}
