#include "shared/sync/webdav.h"
#include "version.h"
#include <cstdlib>
#include <ctime>

SyncResult dav_linux(const SettingsStore &, const std::string &, bool);
static int report(int code, const char *message) {
    char stamp[32]{};
    time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &t);
    fprintf(stderr, "%s [%s] %s\n", stamp, code ? "ERROR" : "INFO", message);
    return code;
}
int main(int argc, char **argv) {
    if (argc == 2 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "--verison"))) {
        puts("TinyCPP config " TCPP_VERSION);
        return 0;
    }
    if (argc == 2 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        puts("Usage: tcpp-config FILE ACTION [VALUE]\n"
             "  --show | --themes | --theme ID | --debug-log on|off | --color on|off\n"
             "  --import JSON | --export JSON | --rollback | --pull HTTPS_URL | --push HTTPS_URL\n"
             "  --version, --verison, -h, --help\n"
             "Defaults: system theme, debug and color off. One explicit action per invocation.\n"
             "Credentials: TCPP_DAV_USER, TCPP_DAV_PASSWORD. Optional CA file: TCPP_DAV_CA.\n"
             "Examples: tcpp-config settings.json --show\n"
             "          tcpp-config settings.json --push https://example.org/dav/settings.json");
        return 0;
    }
    if (argc < 3 || argc > 4) return report(2, "expected FILE ACTION [VALUE], see -h");
    SettingsStore store{argv[1]};
    Settings v{};
    const std::string action = argv[2], value = argc == 4 ? argv[3] : "";
    if (action == "--themes" && argc == 3) {
        for (const Theme &theme : themes) puts(theme.id);
        return 0;
    }
    if (!store.load(v)) return report(1, "cannot read or validate local settings");
    if (action == "--show" && argc == 3) {
        fputs(settings_json(v).c_str(), stdout);
        return 0;
    }
    bool ok = false;
    if (action == "--rollback" && argc == 3) ok = store.rollback();
    else if (value.empty()) return report(2, "missing action value");
    else if (action == "--import") ok = store.import_file(value);
    else if (action == "--export") ok = replace_file(value, settings_json(v));
    else if (action == "--theme") {
        int i = 0;
        while (i < 16 && value != themes[i].id) ++i;
        if (i == 16) return report(2, "unknown theme");
        v.theme = i;
        ok = store.save(v);
    } else if (action == "--debug-log" || action == "--color") {
        if (value != "on" && value != "off") return report(2, "expected on or off");
        (action == "--color" ? v.color : v.debug) = value == "on";
        ok = store.save(v);
    } else if (action == "--push" || action == "--pull") {
        SyncResult r = dav_linux(store, value, action == "--push");
        if (r == SyncResult::conflict) return report(3, "conflict, local settings preserved, check .remote");
        if (r == SyncResult::invalid) return report(2, "invalid HTTPS URL, JSON or strong ETag");
        if (r == SyncResult::network) return report(1, "WebDAV transfer failed");
        ok = r == SyncResult::ok;
    } else return report(2, "unknown action, see -h");
    return ok ? report(0, "settings updated") : report(1, "settings operation failed");
}
