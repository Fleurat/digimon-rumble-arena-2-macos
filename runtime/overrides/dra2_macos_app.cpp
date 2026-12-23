// Início pelo "Digimon Rumble Arena 2.app" (macOS).
//
// O programa de um app não pode ser um script: o macOS atribui o pedido de
// acesso à pasta Mesa ao /bin/bash e nega sem perguntar. Por isso o próprio
// dra2 é o executável do app. Aberto de dentro de um .app e sem argumentos,
// ele faz o que o "Play DRA2.command" faz (settings.txt, imagem do disco,
// .cache/play.log) e se executa de novo com o caminho do ELF. Fora de um .app,
// ou com argumentos, nada muda. O app é montado por tools/make_macos_app.sh.
#if defined(__APPLE__)

#include <CoreFoundation/CoreFoundation.h>
#include <crt_externs.h>
#include <mach-o/dyld.h>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>

namespace
{
    // O app não tem Terminal: o problema aparece numa janela.
    [[noreturn]] void fail(const std::string &message)
    {
        std::fprintf(stderr, "%s\n", message.c_str());
        CFStringRef text = CFStringCreateWithCString(nullptr, message.c_str(), kCFStringEncodingUTF8);
        CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, nullptr, nullptr, nullptr,
                                       CFSTR("Digimon Rumble Arena 2"), text, nullptr, nullptr, nullptr, nullptr);
        std::_Exit(1);
    }

    std::string trim(const std::string &text)
    {
        const size_t first = text.find_first_not_of(" \t\r");
        if (first == std::string::npos)
            return "";
        return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
    }

    // Linhas "nome = valor" do settings.txt; a última de cada nome vale.
    std::map<std::string, std::string> readSettings(const std::string &path)
    {
        std::map<std::string, std::string> settings;
        std::ifstream file(path);
        for (std::string line; std::getline(file, line);)
        {
            const size_t equals = line.find('=');
            if (equals == std::string::npos || trim(line).rfind('#', 0) == 0)
                continue;
            const std::string name = trim(line.substr(0, equals));
            std::string value = line.substr(equals + 1);
            // "disc" é um caminho; as outras são palavras, com nota opcional.
            if (name != "disc")
            {
                value = value.substr(0, value.find('#'));
                std::erase_if(value, [](unsigned char c) { return std::isspace(c); });
                std::transform(value.begin(), value.end(), value.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            }
            if (!trim(value).empty())
                settings[name] = trim(value);
        }
        return settings;
    }

    // A pasta que contém o app ou, se ele foi movido, a anotada no Info.plist.
    std::string projectFolder()
    {
        char path[4096] = "";
        CFBundleRef bundle = CFBundleGetMainBundle();
        if (CFURLRef url = CFBundleCopyBundleURL(bundle))
        {
            CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8 *>(path), sizeof(path));
            CFRelease(url);
        }
        std::string folder(path);
        folder.erase(std::min(folder.rfind('/'), folder.size()));
        if (access((folder + "/settings.txt").c_str(), F_OK) == 0)
            return folder;

        const auto noted = static_cast<CFStringRef>(
            CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("DRA2ProjectFolder")));
        if (noted && CFStringGetFileSystemRepresentation(noted, path, sizeof(path)))
            return path;
        return folder;
    }

    __attribute__((constructor)) void startFromApp()
    {
        if (*_NSGetArgc() > 1)
            return;
        char self[4096];
        uint32_t size = sizeof(self);
        if (_NSGetExecutablePath(self, &size) != 0 || !std::strstr(self, ".app/Contents/MacOS/"))
            return;

        const std::string folder = projectFolder();
        const std::string game = folder + "/dra2-ps2/game";
        // O primeiro acesso à pasta é o que faz o macOS pedir permissão.
        DIR *directory = opendir(game.c_str());
        if (!directory)
            fail("Cannot open the game folder:\n" + game +
                 "\n\nWas it moved? If macOS asked for access and you declined, allow it in "
                 "System Settings > Privacy & Security > Files and Folders.");
        closedir(directory);

        std::map<std::string, std::string> settings = readSettings(folder + "/settings.txt");
        const auto use = [&settings](const char *variable, const char *name, const char *otherwise)
        {
            const auto found = settings.find(name);
            setenv(variable, found != settings.end() ? found->second.c_str() : otherwise, 0);
        };
        use("DRA2_ASPECT", "aspect", "auto");
        use("DRA2_RESOLUTION", "resolution", "2x");
        use("DRA2_WINDOW", "window", "fullscreen");
        use("DRA2_REFRESH", "refresh", "auto");
        use("DRA2_HUD", "hud", "keep");
        use("DRA2_FILTER", "filter", "sharp");
        use("DRA2_TEXTURES", "textures", "full");
        // Pacote de texturas HD: "hd_textures = off", ou a pasta ausente, desliga.
        const std::string pack = folder + "/textures/SLUS-21067/replacements";
        const auto hd = settings.find("hd_textures");
        const bool hdOn = (hd == settings.end() || hd->second != "off") && access(pack.c_str(), F_OK) == 0;
        setenv("DRA2_HD_TEXTURES", hdOn ? pack.c_str() : "off", 0);
        use("DRA2_VOLUME", "volume", "100");
        use("DRA2_VIBRATION", "vibration", "on");

        std::string disc = std::getenv("DRA2_ISO") ? std::getenv("DRA2_ISO") : settings["disc"];
        if (disc.rfind("~/", 0) == 0)
            disc = std::string(std::getenv("HOME") ? std::getenv("HOME") : "") + disc.substr(1);
        if (disc.empty())
            fail("Add a line like this to settings.txt:\n\ndisc = ~/path/to/the game.iso");
        if (!std::ifstream(disc))
            fail("Cannot read the disc image:\n" + disc + "\n\nCheck the \"disc =\" line in settings.txt.");
        setenv("DRA2_ISO", disc.c_str(), 1);

        const std::string cache = folder + "/dra2-ps2/.cache";
        mkdir(cache.c_str(), 0755);
        mkdir((cache + "/vu-images").c_str(), 0755);
        setenv("DRA2_VU_DUMP_DIR", (cache + "/vu-images").c_str(), 0);
        setenv("DRA2_SHADER_LIST", (cache + "/shaders.txt").c_str(), 0);
        setenv("DRA2_GS_BACKEND", "gpu-present", 0);
        setenv("GRANITE_VULKAN_LIBRARY", "/opt/homebrew/lib/libvulkan.1.dylib", 0);

        const int log = open((cache + "/play.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (log >= 0)
        {
            dup2(log, STDOUT_FILENO);
            dup2(log, STDERR_FILENO);
            close(log);
        }
        if (chdir(game.c_str()) != 0)
            fail("Cannot open the game folder:\n" + game);

        std::string elf = game + "/SLUS_210.67";
        char *arguments[] = {self, elf.data(), nullptr};
        execv(self, arguments);
        fail("The game could not be started.");
    }
}

#endif
