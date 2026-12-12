#pragma once

#include <JuceHeader.h>
#include <set>

namespace Fanfare {

class SoundLibraryFavorites {
public:
    static constexpr const char* kFileName = "favorites.json";
    static constexpr int kSchemaVersion = 1;

    void load(const juce::File& libraryRoot) {
        rootDir = libraryRoot;
        favoriteIds.clear();

        const auto file = favoritesFile();
        if (!file.existsAsFile())
            return;

        const auto parsed = juce::JSON::parse(file);
        if (parsed.isArray()) {
            loadArray(parsed);
            return;
        }

        if (auto* obj = parsed.getDynamicObject()) {
            const auto entries = obj->getProperty("favorites");
            if (entries.isArray())
                loadArray(entries);
        }
    }

    bool save() const {
        if (rootDir == juce::File())
            return false;

        if (!rootDir.isDirectory() && !rootDir.createDirectory())
            return false;

        auto obj = std::make_unique<juce::DynamicObject>();
        obj->setProperty("version", kSchemaVersion);

        juce::Array<juce::var> list;
        list.ensureStorageAllocated(static_cast<int>(favoriteIds.size()));
        for (const auto& id : favoriteIds)
            list.add(id);
        obj->setProperty("favorites", list);

        const auto json = juce::JSON::toString(juce::var(obj.release()), true);
        const auto target = favoritesFile();
        const auto temp = rootDir.getChildFile(juce::String(kFileName) + ".tmp");

        if (temp.replaceWithText(json, false, false, "\n") && temp.moveFileTo(target))
            return true;

        temp.deleteFile();
        return target.replaceWithText(json, false, false, "\n");
    }

    bool isFavorite(const juce::String& id) const {
        return id.isNotEmpty() && favoriteIds.find(id) != favoriteIds.end();
    }

    bool toggle(const juce::String& id, bool* savedOk = nullptr) {
        if (id.isEmpty()) {
            if (savedOk != nullptr)
                *savedOk = false;
            return false;
        }

        bool nowFavorite = false;
        const auto it = favoriteIds.find(id);
        if (it != favoriteIds.end()) {
            favoriteIds.erase(it);
            nowFavorite = false;
        } else {
            favoriteIds.insert(id);
            nowFavorite = true;
        }

        const bool ok = save();
        if (savedOk != nullptr)
            *savedOk = ok;
        return nowFavorite;
    }

    int count() const { return static_cast<int>(favoriteIds.size()); }
    const juce::File& root() const { return rootDir; }
    juce::File favoritesFile() const { return rootDir.getChildFile(kFileName); }

private:
    void loadArray(const juce::var& arr) {
        if (const auto* values = arr.getArray()) {
            for (const auto& entry : *values) {
                const auto id = entry.toString().trim();
                if (id.isNotEmpty())
                    favoriteIds.insert(id);
            }
        }
    }

    juce::File rootDir;
    std::set<juce::String> favoriteIds;
};

} // namespace Fanfare
