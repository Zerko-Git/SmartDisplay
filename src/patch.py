from pathlib import Path
d=Path('xdg-desktop-portal-hyprland-1.5.0')
p=d/'hyprland-share-picker/Picker.cpp'
s=p.read_text().replace('\n}\n\nCPicker::~','''
    if(smartAllowed())
        m_outputs.emplace_back(SOutputEntry{.name="Smart Display"});
}

CPicker::~''').replace('std::string label  = OUTPUT.name;', 'std::string label  = OUTPUT.name == "Smart Display" ? "SmartDisplay" : OUTPUT.name;').replace('const auto REGION = selectRegion(m_outputs);','''auto physical=m_outputs;
        std::erase_if(physical,[](const auto& out){return out.name=="Smart Display";});
        const auto REGION=selectRegion(physical);''')
p.write_text('#include "smart.hpp"\n'+s)
p=d/'src/shared/ScreencopyShared.cpp'
s=p.read_text().replace('data.output = selection.substr(7);','''data.output = selection.substr(7);
        if(data.output=="Smart Display" && smartAllowed()) {
            data.type=TYPE_OUTPUT;
            data.allowToken=false;
            return data;
        }''').replace('CProcess   proc(CUSTOM_PICKER ? *PCUSTOMPICKER : "hyprland-share-picker", args);','''auto picker=smartPath("hyprland-share-picker");
    CProcess proc(CUSTOM_PICKER ? *PCUSTOMPICKER : picker.c_str(),args);''')
p.write_text('#include "smart.hpp"\n'+s)
p=d/'src/portals/Screencopy.hpp'
p.write_text(p.read_text().replace('        } sharingData;','        } sharingData;\n        int smartPid=0;'))
p=d/'src/portals/Screencopy.cpp'
s=p.read_text().replace('        PSESSION->session.release();','''        if(PSESSION->smartPid>0 && waitpid(PSESSION->smartPid,nullptr,WNOHANG)==0) {
            kill(PSESSION->smartPid,SIGKILL);
            waitpid(PSESSION->smartPid,nullptr,0);
        }
        PSESSION->smartPid=0;
        PSESSION->session.release();''',1)
s=s.replace('dbUasv CScreencopyPortal::onStart',Path('portal.part').read_text()+'\ndbUasv CScreencopyPortal::onStart').replace('if (PSESSION->sharingData.active || !startSharing(PSESSION))','''const bool smart=PSESSION->selection.type==TYPE_OUTPUT && PSESSION->selection.output=="Smart Display";
    if (PSESSION->sharingData.active || !(smart?startSmart(PSESSION):startSharing(PSESSION)))''')
p.write_text('#include "smart.hpp"\n#include <sys/wait.h>\n#include <poll.h>\n#include <fcntl.h>\n#include <sys/prctl.h>\n'+s)
