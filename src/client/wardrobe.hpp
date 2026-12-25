#pragma once
#include <cstdint>

namespace skybox {
// The slots use the same order as the outfit bits. Each colour column
// is a coordinated outfit, but every piece stores its own three bits.
namespace cloth {
enum Slot { Hat, Shirt, Jacket, Gloves, Pants, Shoes, Back, Count };
struct Swatch {
    const char* name;
    uint32_t rgb;
};
inline constexpr Swatch palette[Count][8] = {
    {{"Buckskin",0xC18D5A},{"Graphite",0x45484F},{"Spruce",0x31594D},{"Sienna",0xA85F3B},
     {"Indigo",0x354B73},{"Wine",0x813E4F},{"Pearl",0xE3D8C0},{"Moss",0x7D8553}},
    {{"Oat",0xDFCBAD},{"Smoke",0x85838A},{"Mist",0x9AC9B4},{"Clay",0xCF7250},
     {"Sky",0x8FB6D2},{"Rose",0xD89798},{"Ivory",0xF2EDE4},{"Sage",0xA6B387}},
    {{"Rust",0xCB512E},{"Graphite",0x404752},{"Pine",0x287461},{"Ochre",0xD99A33},
     {"Glacier",0x397BA8},{"Merlot",0xA13550},{"Pearl",0xDDDACD},{"Sage",0x859568}},
    {{"Carbon",0x332C2E},{"Silver",0x868D95},{"Spruce",0x356055},{"Saddle",0x9D5834},
     {"Navy",0x304664},{"Garnet",0x77334B},{"Fawn",0xC7A477},{"Olive",0x67683D}},
    {{"Denim",0x465164},{"Coal",0x2F3038},{"Fir",0x31534B},{"Sable",0x754939},
     {"Slate",0x617F9E},{"Plum",0x694659},{"Khaki",0xBDAC87},{"Olive",0x656D45}},
    {{"Saddle",0x8A5131},{"Graphite",0x45444B},{"Cedar",0x485F54},{"Honey",0xB5773C},
     {"Marine",0x405C77},{"Oxblood",0x803845},{"Sand",0xC5A57B},{"Lichen",0x7D7749}},
    {{"Walnut",0x8C5735},{"Graphite",0x535765},{"Pine",0x326959},{"Gold",0xCB8730},
     {"Harbor",0x426D90},{"Berry",0x964252},{"Canvas",0xC9AD81},{"Olive",0x81834B}},
};
} // namespace cloth

inline constexpr int wardrobeIndex(uint32_t colors,int slot) {
    return slot>=0 && slot<cloth::Count ? int((colors>>(3*slot))&7u) : 0;
}
inline constexpr uint32_t withWardrobeColor(uint32_t colors,int slot,int index) {
    if (slot<0 || slot>=cloth::Count || index<0 || index>=8) return colors;
    const int shift=3*slot;
    return (colors&~(7u<<shift)) | (uint32_t(index)<<shift);
}
inline constexpr uint32_t wardrobeColor(int slot,int index) {
    if (slot<0 || slot>=cloth::Count) return 0;
    return cloth::palette[slot][index>=0 && index<8 ? index : 0].rgb;
}
inline constexpr const char* wardrobeName(int slot,int index) {
    if (slot<0 || slot>=cloth::Count) return "";
    return cloth::palette[slot][index>=0 && index<8 ? index : 0].name;
}
} // namespace skybox
