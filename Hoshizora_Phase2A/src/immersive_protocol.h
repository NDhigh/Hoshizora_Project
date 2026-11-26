#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace rgb::immersive {
// Interoperability contract recovered from the local iGameEasyCalc binary.
// The vendor hashes the ANSI path to its original desktop helper, not ours.
using Key = std::array<uint8_t, 8>;
inline Key PathKey(const std::string& path) {
    Key key{'c','o','l','o','r','f','u','l'};
    for (size_t i=0; i<path.size(); ++i)
        key[i%8] = static_cast<uint8_t>((key[i%8]^static_cast<uint8_t>(path[i]))*2);
    return key;
}
inline Key TimeKey(Key key, int day, int minute, int second) {
    const uint8_t t=static_cast<uint8_t>((day+minute)*(second+1));
    for(auto& b:key) b=static_cast<uint8_t>(b+t);
    return key;
}
}
