#include "TextStudioCore.hpp"

#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr char PATHS_KEY[] = "text-studio-font-paths";
    constexpr char NAMES_KEY[] = "text-studio-font-names";
    constexpr char SELECTED_KEY[] = "text-studio-selected-font";

    std::string getFileName(std::string const& path) {
        auto position = path.find_last_of("/\\");

        return position == std::string::npos
            ? path
            : path.substr(position + 1);
    }

    std::string getLowerExtension(std::string const& filename) {
        auto position = filename.find_last_of('.');

        if (position == std::string::npos) {
            return "";
        }

        std::string extension = filename.substr(position);

        std::transform(
            extension.begin(),
            extension.end(),
            extension.begin(),
            [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            }
        );

        return extension;
    }

    bool isInsideFontDirectory(std::string const& path) {
        std::string directory =
            Mod::get()->getSaveDir().string() + "/fonts/";

        return path.size() > directory.size() &&
            path.compare(0, directory.size(), directory) == 0;
    }
}

namespace text_studio {

    std::vector<std::string> getFontPaths() {
        return Mod::get()->getSavedValue<std::vector<std::string>>(
            PATHS_KEY,
            {}
        );
    }

    std::vector<std::string> getFontNames() {
        return Mod::get()->getSavedValue<std::vector<std::string>>(
            NAMES_KEY,
            {}
        );
    }

    int getSelectedFont() {
        return Mod::get()->getSavedValue<int>(
            SELECTED_KEY,
            0
        );
    }

    void setSelectedFont(int index) {
        auto paths = getFontPaths();

        if (paths.empty()) {
            index = 0;
        }
        else {
            index = std::clamp(
                index,
                0,
                static_cast<int>(paths.size()) - 1
            );
        }

        Mod::get()->setSavedValue(SELECTED_KEY, index);
    }

    bool importFont(asp::fs::Path const& source) {
        auto sourceString = source.string();
        auto filename = getFileName(sourceString);

        if (getLowerExtension(filename) != ".ttf") {
            return false;
        }

        auto dataResult = utils::file::readBinary(source);

        if (!dataResult) {
            return false;
        }

        auto data = std::move(dataResult).unwrap();

        auto fontsDirectory =
            Mod::get()->getSaveDir().string() + "/fonts";

        auto directoryResult = utils::file::createDirectoryAll(
            asp::fs::Path{fontsDirectory}
        );

        if (!directoryResult) {
            return false;
        }

        auto paths = getFontPaths();
        auto names = getFontNames();

        // Ищем свободное имя, чтобы повторный импорт
        // не перезаписывал уже сохранённый шрифт.
        int number = 1;
        std::string savedFilename;
        std::string destinationString;

        do {
            savedFilename =
                "font_" + std::to_string(number) + ".ttf";

            destinationString =
                fontsDirectory + "/" + savedFilename;

            ++number;
        }
        while (
            std::find(
                paths.begin(),
                paths.end(),
                destinationString
            ) != paths.end()
        );

        auto destination = asp::fs::Path{destinationString};

        auto writeResult = utils::file::writeBinary(
            destination,
            data
        );

        if (!writeResult) {
            return false;
        }

        paths.push_back(destination.string());
        names.push_back(filename);

        Mod::get()->setSavedValue(PATHS_KEY, paths);
        Mod::get()->setSavedValue(NAMES_KEY, names);

        setSelectedFont(static_cast<int>(paths.size()) - 1);

        return true;
    }

    bool removeFont(int index) {
        auto paths = getFontPaths();
        auto names = getFontNames();

        if (
            index < 0 ||
            index >= static_cast<int>(paths.size())
        ) {
            return false;
        }

        const std::string path = paths[index];

        // Не позволяем удалять файлы за пределами
        // собственной папки импортированных шрифтов.
        if (!isInsideFontDirectory(path)) {
            return false;
        }

        // Удаляем физический файл. Если его уже нет,
        // всё равно разрешаем убрать запись из библиотеки.
        if (std::remove(path.c_str()) != 0 && errno != ENOENT) {
            return false;
        }

        int oldSelected = getSelectedFont();

        paths.erase(paths.begin() + index);

        if (index < static_cast<int>(names.size())) {
            names.erase(names.begin() + index);
        }

        Mod::get()->setSavedValue(PATHS_KEY, paths);
        Mod::get()->setSavedValue(NAMES_KEY, names);

        if (paths.empty()) {
            setSelectedFont(0);
        }
        else {
            int newSelected = oldSelected;

            if (oldSelected > index) {
                newSelected = oldSelected - 1;
            }
            else if (oldSelected == index) {
                newSelected = std::min(
                    index,
                    static_cast<int>(paths.size()) - 1
                );
            }

            setSelectedFont(newSelected);
        }

        return true;
    }
}