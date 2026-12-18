#include "goldsrc/bsp.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using goldsrc::bsp::Document;
using goldsrc::bsp::Error;
using goldsrc::bsp::LumpIndex;

static void put_u32(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t v) {
    bytes[at] = static_cast<std::uint8_t>(v & 0xffu);
    bytes[at + 1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
    bytes[at + 2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
    bytes[at + 3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
}

int main() {
    // Minimal synthetic BSP30 containing an entity lump and fourteen empty lumps.
    std::vector<std::uint8_t> fixture(124 + 4, 0);
    put_u32(fixture, 0, 30);
    put_u32(fixture, 4, 124);
    put_u32(fixture, 8, 4);
    fixture[124] = '{';
    fixture[125] = '}';
    fixture[126] = '\n';
    fixture[127] = 0;

    Document doc;
    Error error;
    assert(Document::parse(fixture, doc, &error));
    assert(doc.version() == 30);
    assert(doc.entities_text() == "{}\n");

    assert(doc.set_entities("{\n\"classname\" \"worldspawn\"\n}\n", &error));
    std::vector<std::uint8_t> saved;
    assert(doc.serialize(saved, &error));

    Document reparsed;
    assert(Document::parse(saved, reparsed, &error));
    assert(reparsed.entities_text() == "{\n\"classname\" \"worldspawn\"\n}\n");
    assert(reparsed.lump(LumpIndex::Entities).data.back() == 0);

    // Reject truncated files and unsupported versions.
    std::vector<std::uint8_t> truncated(20, 0);
    assert(!Document::parse(truncated, reparsed, &error));

    std::vector<std::uint8_t> wrong_version(124, 0);
    put_u32(wrong_version, 0, 29);
    assert(!Document::parse(wrong_version, reparsed, &error));

    std::cout << "BSP tests passed\n";
    return 0;
}
