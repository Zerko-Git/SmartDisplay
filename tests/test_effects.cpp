#include "graphics.hpp"
#undef NDEBUG
#include <cassert>
#include <vector>

// Exercise the real shader on an artificial frame without a desktop capture.
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  Graphics g;
  constexpr int n = 256;
  g.init(nullptr, n, n);
  std::vector<unsigned> input(n*n), out(n*n);
  for (int i=0; i<n*n; ++i)
    input[i] = 0xff000000u | ((i*2654435761u) & 0xffffffu);
  glBindTexture(GL_TEXTURE_2D, g.result);
  glTexSubImage2D(GL_TEXTURE_2D,0,0,0,n,n,GL_BGRA,GL_UNSIGNED_BYTE,input.data());
  g.read(out.data());
  assert(out == input);
  g.pixelate = 100;
  g.read(out.data());
  assert(out[0] == out[1] && out[0] != out[n-1]);
  g.pixelate = 0;
  g.blur = 100;
  std::vector<unsigned> last = input;
  for (g.style=0;g.style<4;++g.style) {
    g.read(out.data());
    assert(out != input && out != last && out[0] != 0);
    last = out;
  }
  g.blur = 0;
  g.read(out.data());
  assert(out == input);
  assert(glGetError() == GL_NO_ERROR);
}
