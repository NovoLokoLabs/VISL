#pragma once

// Relative to the plugin directory, after Windows path normalization. Reserve room
// for the hex range suffix in the 90-byte visl_file request. No media decoders
// use these file types directly. They use the ordinary file/seek interfaces.
static inline bool ranged_asset(const char *name) {
    char path[73];
    unsigned n = 0, leaf = 0;
    for (; name[n]; ++n) {
        char c = name[n];
        if (n >= sizeof path - 1 || c < 32 || c == ':' || c == '\\' || c == '|' || c == '@' ||
            (c == '.' && name[n + 1] == '.')) return false;
        if (c == '/') {
            if (n == leaf || (n == leaf + 1 && name[leaf] == '.')) return false;
            leaf = n + 1;
        }
        path[n] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    path[n] = 0;
    auto equals = [](const char *a, const char *b) {
        while (*a && *a == *b) ++a, ++b;
        return *a == *b;
    };
    if (equals(path, "homestead/pictures.pack") || equals(path, "homestead/designs.tsv") ||
        equals(path, "homestead/furnishings.tsv")) return true;
    // Optional local BikeLife cache. Keep converted fragments distinct
    // from the PC originals and never pass them to the drawable loader.
    static const char cache[] = "tdbbikelife/visl/";
    if (leaf == sizeof(cache) - 1 && n > leaf + 4) {
        bool match = true;
        for (unsigned i = 0; i < leaf; ++i)
            if (path[i] != cache[i]) match = false;
        if (match)
            return equals(path + n - 4, ".pft") || equals(path + leaf, "vehiclecontent.zmt") ||
                   equals(path + leaf, "vehiclehandling.zmt");
    }
    static const char root[] = "tdbbikelife/bikes/";
    if (leaf <= sizeof root || n <= leaf + 4) return false;
    for (unsigned i = 0; i < sizeof root - 1; ++i)
        if (path[i] != root[i]) return false;
    const char *ext = path + n - 4;
    return equals(ext, ".zft") || equals(ext, ".zmt") || equals(path + n - 5, ".ctex") ||
           equals(path + leaf, "handling.bin");
}
