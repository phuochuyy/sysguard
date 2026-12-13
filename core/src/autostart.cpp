#include "sysguard/autostart.hpp"

namespace sysguard {

std::string_view to_string(AutostartSource source) {
    switch (source) {
        case AutostartSource::SystemdUnit:
            return "systemd";
        case AutostartSource::Cron:
            return "cron";
        case AutostartSource::XdgAutostart:
            return "xdg";
    }
    return "unknown";
}

}  // namespace sysguard
