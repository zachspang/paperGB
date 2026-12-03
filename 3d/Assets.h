#pragma once

#include <SDL.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// Full path of a file in the "assets" folder next to the executable.
inline std::string assetPath(const char* fileName)
{
    std::string path;
    if (char* base = SDL_GetBasePath())
    {
        path = base;
        SDL_free(base);
    }
    return path + "assets/" + fileName;
}

// Reads a whole file into memory. Returns an empty vector if the file can't be read.
inline std::vector<uint8_t> readFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}
