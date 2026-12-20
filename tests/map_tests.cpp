#include "goldsrc/map.hpp"

#include <cassert>
#include <iostream>
#include <string>

using namespace goldsrc::map;

static const char* kFixture = R"MAP(
// GoldSrc legacy MAP fixture
{
"classname" "worldspawn"
"message" "A \"quoted\" map"
{
( 0 0 0 ) ( 0 128 0 ) ( 128 128 0 ) BRICK 0 0 0 1 1
( 0 0 0 ) ( 128 128 0 ) ( 128 0 0 ) BRICK 16 -8 15 0.5 0.5
}
}
{
"classname" "light"
"origin" "64 64 48"
}
)MAP";

static const char* kValve220Fixture = R"MAP(
{
"classname" "worldspawn"
{
( 0 0 0 ) ( 0 64 0 ) ( 64 64 0 ) CONCRETE [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
( 0 0 0 ) ( 0 64 0 ) ( 64 64 0 ) {LADDER3A [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
}
}
)MAP";

int main() {
    Document doc;
    std::string error;
    assert(Document::parse(kFixture, doc, &error));
    assert(doc.entities.size() == 2);
    assert(doc.entities[0].brushes.size() == 1);
    assert(doc.entities[0].brushes[0].faces.size() == 2);
    assert(doc.entities[0].find_property("classname") &&
           *doc.entities[0].find_property("classname") == "worldspawn");
    assert(doc.entities[0].find_property("message") &&
           *doc.entities[0].find_property("message") == "A \"quoted\" map");

    doc.entities[1].set_property("targetname", "test_light");
    std::string serialized;
    assert(doc.serialize(serialized, &error));

    Document reparsed;
    assert(Document::parse(serialized, reparsed, &error));
    assert(reparsed.entities.size() == 2);
    assert(reparsed.entities[0].brushes[0].faces[1].shift_u == 16);
    assert(reparsed.entities[1].find_property("targetname") &&
           *reparsed.entities[1].find_property("targetname") == "test_light");

    Document valve220;
    assert(Document::parse(kValve220Fixture, valve220, &error));
    const Face& face = valve220.entities[0].brushes[0].faces[0];
    assert(face.mapping == TextureMapping::Valve220);
    assert(face.u_axis[0] == 1 && face.v_axis[1] == -1);
    assert(valve220.entities[0].brushes[0].faces[1].texture == "{LADDER3A");
    assert(valve220.serialize(serialized, &error));
    Document valve220RoundTrip;
    assert(Document::parse(serialized, valve220RoundTrip, &error));
    assert(valve220RoundTrip.entities[0].brushes[0].faces[0].mapping == TextureMapping::Valve220);

    Document invalid;
    assert(!Document::parse("{ \"classname\" }", invalid, &error));
    assert(!Document::parse("{ { (0 0 0) (1 0 0) (0 1 0) TEX 0 0 0 0 1 } }", invalid, &error));
    assert(!Document::parse("{ { (0 0 0) (1 0 0) (0 1 0) TEX [ 1 0 0 ] [ 0 1 0 0 ] 0 1 1 } }", invalid, &error));
    assert(!Document::parse("/* unterminated", invalid, &error));


    Document validation_doc;
    Entity validation_world;
    validation_world.properties.push_back({"classname", "worldspawn"});
    validation_world.properties.push_back({"message", "first"});
    validation_world.properties.push_back({"message", "duplicate"});
    Brush invalid_brush;
    Face invalid_face;
    invalid_face.texture = "";
    invalid_face.points[0] = {0, 0, 0};
    invalid_face.points[1] = {1, 0, 0};
    invalid_face.points[2] = {2, 0, 0};
    invalid_face.scale_u = 0;
    invalid_brush.faces.push_back(invalid_face);
    validation_world.brushes.push_back(invalid_brush);
    validation_doc.entities.push_back(validation_world);
    Entity point_entity;
    point_entity.properties.push_back({"classname", "light"});
    validation_doc.entities.push_back(point_entity);
    Entity duplicate_world;
    duplicate_world.properties.push_back({"classname", "worldspawn"});
    validation_doc.entities.push_back(duplicate_world);

    const auto issues = validate(validation_doc);
    assert(issues.size() >= 6);
    bool found_degenerate = false;
    bool found_duplicate_property = false;
    bool found_missing_origin = false;
    bool found_worldspawn_count = false;
    for (const auto& issue : issues) {
        found_degenerate |= issue.message == "face points are collinear or coincident";
        found_duplicate_property |= issue.message == "duplicate entity property key: message";
        found_missing_origin |= issue.message == "point entity has no origin";
        found_worldspawn_count |= issue.message == "expected exactly one worldspawn entity";
    }
    assert(found_degenerate);
    assert(found_duplicate_property);
    assert(found_missing_origin);
    assert(found_worldspawn_count);

    std::cout << "MAP tests passed\n";
    return 0;
}
