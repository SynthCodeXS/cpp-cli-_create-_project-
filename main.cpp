#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

// Цвета для консоли
const std::string RESET = "\033[0m";
const std::string GREEN = "\033[32m";
const std::string CYAN = "\033[36m";
const std::string YELLOW = "\033[33m";
const std::string RED = "\033[31m";

struct ProjectConfig {
    std::string name;
    std::string cppStandard;
    bool isQt = false;
    bool useVcpkg = false;
    std::string compiler;
    std::string vcpkgPath;
};

int getChoice(const std::string& prompt, const std::vector<std::string>& options) {
    std::cout << CYAN << "? " << RESET << prompt << "\n";
    for (size_t i = 0; i < options.size(); ++i) {
        std::cout << "  " << (i + 1) << ") " << options[i] << "\n";
    }
    std::cout << CYAN << "Выбор (1-" << options.size() << "): " << RESET;

    int choice;
    while (!(std::cin >> choice) || choice < 1 || choice > static_cast<int>(options.size())) {
        std::cout << RED << "Неверный ввод. Попробуйте снова: " << RESET;
        std::cin.clear();
        std::cin.ignore(10000, '\n');
    }
    return choice - 1;
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream file(path);
    if (file.is_open()) {
        file << content;
        file.close();
        std::cout << GREEN << "  Создан: " << RESET << path.string() << "\n";
    } else {
        std::cerr << RED << "  Ошибка создания: " << RESET << path.string() << "\n";
    }
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return std::tolower(c); });
    return s;
}

std::string getEnvVar(const std::string& key) {
    const char* val = std::getenv(key.c_str());
    return val == nullptr ? "" : std::string(val);
}

std::string generateVcpkgJson(const ProjectConfig& config) {
    std::string lowerName = toLower(config.name);
    std::string content = R"({
  "name": ")" + lowerName + R"(",
  "version-string": "0.1.0",
  "dependencies": [
)";
    if (config.isQt) content += "    \"qtbase\"\n";
    content += "  ]\n}\n";
    return content;
}

std::string generateCMake(const ProjectConfig& config) {
    std::string content = "cmake_minimum_required(VERSION 3.20)\n\n";
    content += "project(" + config.name + " LANGUAGES CXX)\n\n";
    content += "set(CMAKE_CXX_STANDARD " + config.cppStandard + ")\n";
    content += "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n\n";

    // === ДОБАВЛЕНО: Явное указание папки для EXE файлов ===
    // Все exe будут попадать в папку build/bin/ (или build/bin/Debug)
    content += "set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY \"${CMAKE_BINARY_DIR}/bin\")\n";
    content += "set(CMAKE_LIBRARY_OUTPUT_DIRECTORY \"${CMAKE_BINARY_DIR}/bin\")\n";
    content += "set(CMAKE_RUNTIME_OUTPUT_DIRECTORY \"${CMAKE_BINARY_DIR}/bin\")\n\n";
    // ======================================================

    if (config.isQt) {
        content += "find_package(Qt6 REQUIRED COMPONENTS Widgets)\n";
        content += "set(CMAKE_AUTOMOC ON)\n";
        content += "set(CMAKE_AUTORCC ON)\n";
        content += "set(CMAKE_AUTOUIC ON)\n\n";
    }

    content += "add_executable(" + config.name + " src/main.cpp)\n\n";

    if (config.isQt) {
        content += "target_link_libraries(" + config.name + " PRIVATE Qt6::Widgets)\n";
        content += "if(WIN32)\n";
        content += "    set_target_properties(" + config.name + " PROPERTIES WIN32_EXECUTABLE ON)\n";
        content += "endif()\n";
    }
    return content;
}

std::string generatePresets(const ProjectConfig& config) {
    std::string generator = "";
    std::string cacheVars = "";

    if (config.compiler == "MinGW") {
        generator = "\"MinGW Makefiles\"";
    } else if (config.compiler == "Clang") {
        generator = "\"Ninja\"";
        cacheVars += "\"CMAKE_CXX_COMPILER\": \"clang++\",";
        cacheVars += "\"CMAKE_C_COMPILER\": \"clang\",";
    } else if (config.compiler == "CL (MSVC)") {
        generator = "\"Visual Studio 17 2022\"";
    } else if (config.compiler == "Clang-cl") {
        generator = "\"Visual Studio 17 2022\"";
        cacheVars += "\"CMAKE_GENERATOR_TOOLSET\": \"ClangCL\",";
    }

    if (config.useVcpkg) {
        std::string vcpkgRootEnv = getEnvVar("VCPKG_ROOT");
        if (!vcpkgRootEnv.empty()) {
            cacheVars += "\"CMAKE_TOOLCHAIN_FILE\": \"$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake\",";
        } else {
            std::string fixedPath = config.vcpkgPath;
            std::replace(fixedPath.begin(), fixedPath.end(), '\\', '/');
            cacheVars += "\"CMAKE_TOOLCHAIN_FILE\": \"" + fixedPath + "/scripts/buildsystems/vcpkg.cmake\",";
        }
    }

    if (!cacheVars.empty() && cacheVars.back() == ',') cacheVars.pop_back();

    std::string content = R"({
    "version": 3,
    "configurePresets": [
        {
            "name": "default",
            "displayName": "Default Config",
            "description": "Generated by clic",
            "binaryDir": "${sourceDir}/build",
)";
    if (!generator.empty()) {
        content += "            " + std::string("\"generator\": ") + generator + ",\n";
    }
    content += "            \"cacheVariables\": {\n";
    content += "                " + cacheVars + "\n";
    content += "            }\n";
    content += "        }\n";
    content += "    ]\n";
    content += "}";
    return content;
}

// === ВОТ ЗДЕСЬ БЫЛА ОШИБКА, ТЕПЕРЬ ИСПРАВЛЕНО ===
std::string generateMain(const ProjectConfig& config) {
    if (config.isQt) {
        // Мы разрываем R-строку: R"(...)" + config.cppStandard + R"(...)"
        // В итоге в файл запишется: QString message = "Hello Qt6 C++ 20";
        return R"(#include <QApplication>
#include <QPushButton>
#include <QString>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QString message = "Hello Qt6 C++ )" + config.cppStandard + R"(";
    QPushButton button(message);
    button.resize(300, 100);
    button.show();
    return app.exec();
}
)";
    } else {
        // То же самое для консоли
        return R"(#include <iostream>
#ifdef _WIN32
#include <windows.h>
#endif

int main() {
    #ifdef _WIN32
    SetConsoleOutputCP(65001);
    #endif
    std::cout << "Hello C++ )" + config.cppStandard + R"(" << std::endl;
    return 0;
}
)";
    }
}
// =================================================

int main(int argc, char* argv[]) {
    #ifdef _WIN32
        SetConsoleOutputCP(65001);
        SetConsoleCP(65001);
    #else
        std::setlocale(LC_ALL, "");
    #endif

    std::string programName = fs::path(argv[0]).filename().string();
    if (argc < 3 || std::string(argv[1]) != "init") {
        std::cout << YELLOW << "Использование: " << programName << " init <имя_проекта>" << RESET << "\n";
        return 1;
    }

    ProjectConfig config;
    config.name = argv[2];

    if (fs::exists(config.name)) {
        std::cerr << RED << "Ошибка: Папка '" << config.name << "' уже существует." << RESET << "\n";
        return 1;
    }

    std::cout << GREEN << "=== Настройка проекта C++: " << config.name << " ===" << RESET << "\n\n";

    std::vector<std::string> standards = {"17", "20", "23", "26"};
    config.cppStandard = standards[getChoice("Выберите стандарт C++:", standards)];

    std::vector<std::string> types = {"Чистый C++ (Консоль)", "Qt6 (GUI)"};
    config.isQt = (getChoice("Выберите тип проекта:", types) == 1);

    std::vector<std::string> yn = {"Нет", "Да"};
    config.useVcpkg = (getChoice("Использовать vcpkg?", yn) == 1);

    if (config.useVcpkg) {
        std::string envPath = getEnvVar("VCPKG_ROOT");
        if (envPath.empty()) {
            std::cout << YELLOW << "\n[!] Переменная VCPKG_ROOT не найдена." << RESET << "\n";
            std::cout << "Введите путь к папке vcpkg (например C:\\vcpkg):\n> ";
            std::cin.ignore();
            std::getline(std::cin, config.vcpkgPath);
            if (!config.vcpkgPath.empty() && config.vcpkgPath.front() == '"') config.vcpkgPath.erase(0, 1);
            if (!config.vcpkgPath.empty() && config.vcpkgPath.back() == '"') config.vcpkgPath.pop_back();
        } else {
            std::cout << GREEN << "Найден vcpkg: " << envPath << RESET << "\n";
        }
    }

    std::vector<std::string> compilers = {"MinGW", "Clang", "CL (MSVC)", "Clang-cl"};
    config.compiler = compilers[getChoice("Выберите компилятор:", compilers)];

    std::cout << "\n" << YELLOW << "Генерация файлов..." << RESET << "\n";

    try {
        fs::create_directory(config.name);
        fs::path srcPath = fs::path(config.name) / "src";
        fs::create_directory(srcPath);

        writeFile(fs::path(config.name) / "CMakeLists.txt", generateCMake(config));
        writeFile(fs::path(config.name) / "CMakePresets.json", generatePresets(config));
        writeFile(srcPath / "main.cpp", generateMain(config));

        if (config.useVcpkg) {
            writeFile(fs::path(config.name) / "vcpkg.json", generateVcpkgJson(config));
        }

    } catch (const std::exception& e) {
        std::cerr << RED << "Системная ошибка: " << e.what() << RESET << "\n";
        return 1;
    }

    std::cout << "\n" << GREEN << "Готово!" << RESET << "\n";
    if (config.compiler == "Clang-cl") {
        std::cout << YELLOW << "Внимание: Для Clang-cl нужен компонент 'C++ Clang Compiler for Windows' в VS Installer." << RESET << "\n";
    }

    std::cout << "Запуск:\n  cd " << config.name << "\n  cmake --preset default\n  cmake --build build\n";

    return 0;
}