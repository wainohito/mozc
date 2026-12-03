// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#include "haiku/input_method/flat_icon.h"

#include <cstdint>
#include <optional>
#include <vector>

#include "testing/gunit.h"

namespace mozc {
namespace haiku {
namespace {

using Point = FlatIconWriter::Point;
using Vertex = FlatIconWriter::Vertex;
using Bytes = std::vector<uint8_t>;

Vertex Straight(float x, float y) { return Vertex{{x, y}, {x, y}, {x, y}}; }

// read_coord() of Haiku's FlatIconFormat.cpp.
float ReadCoord(const Bytes& bytes, size_t& pos) {
  const uint8_t value = bytes[pos++];
  if ((value & 0x80) == 0) {
    return static_cast<float>(value) - 32;
  }
  const uint16_t coord = ((value & 0x7f) << 8) | bytes[pos++];
  return coord / 102.0f - 128;
}

TEST(FlatIconWriterTest, EmptyIcon) {
  EXPECT_EQ(FlatIconWriter().Build(), (Bytes{'n', 'c', 'i', 'f', 0, 0, 0}));
}

TEST(FlatIconWriterTest, Styles) {
  FlatIconWriter writer;
  EXPECT_EQ(writer.AddSolidStyle(1, 2, 3, 255), 0);
  EXPECT_EQ(writer.AddSolidStyle(4, 5, 6, 7), 1);
  EXPECT_EQ(writer.Build(), (Bytes{'n', 'c', 'i', 'f', 2,  // styles
                                   3, 1, 2, 3,             // no alpha
                                   1, 4, 5, 6, 7,          // with alpha
                                   0, 0}));
}

TEST(FlatIconWriterTest, StraightPathAndShape) {
  FlatIconWriter writer;
  ASSERT_EQ(writer.AddSolidStyle(0, 0, 0, 255), 0);
  ASSERT_EQ(writer.AddPath({Straight(0, 0), Straight(64, 0), Straight(-32, 95)}),
            0);
  ASSERT_TRUE(writer.AddShape(0, {0}, true));
  EXPECT_EQ(writer.Build(),
            (Bytes{'n', 'c', 'i', 'f', 1, 3, 0, 0, 0,  // style
                   1,                                // paths
                   0x0a, 3,                          // closed, no curves
                   32, 32, 96, 32, 0, 127,           // one byte coordinates
                   1,                                // shapes
                   10, 0, 1, 0, 0x04}));             // hinting
}

TEST(FlatIconWriterTest, CurvedPath) {
  FlatIconWriter writer;
  const std::vector<Vertex> vertices = {
      Vertex{{10.5f, 20}, {8.25f, 20}, {12.75f, 20}},
      Straight(30, 40),
  };
  ASSERT_EQ(writer.AddPath(vertices), 0);
  const Bytes bytes = writer.Build();
  size_t pos = 5;  // magic, style count
  ASSERT_EQ(bytes[pos++], 1);     // path count
  EXPECT_EQ(bytes[pos++], 0x02);  // closed, with curves
  ASSERT_EQ(bytes[pos++], 2);
  for (const Vertex& vertex : vertices) {
    for (const Point& p : {vertex.point, vertex.in, vertex.out}) {
      EXPECT_NEAR(ReadCoord(bytes, pos), p.x, 1 / 102.0f);
      EXPECT_NEAR(ReadCoord(bytes, pos), p.y, 1 / 102.0f);
    }
  }
  EXPECT_EQ(bytes[pos++], 0);  // shape count
  EXPECT_EQ(pos, bytes.size());
}

TEST(FlatIconWriterTest, OutOfRangeCoordinatesAreClamped) {
  FlatIconWriter writer;
  ASSERT_EQ(writer.AddPath({Straight(-500, 500), Straight(150.5f, -64)}), 0);
  const Bytes bytes = writer.Build();
  size_t pos = 8;
  EXPECT_NEAR(ReadCoord(bytes, pos), -128, 0.01f);
  EXPECT_NEAR(ReadCoord(bytes, pos), 192, 0.01f);
  EXPECT_NEAR(ReadCoord(bytes, pos), 150.5f, 0.01f);
  EXPECT_NEAR(ReadCoord(bytes, pos), -64, 0.01f);
}

TEST(FlatIconWriterTest, Limits) {
  FlatIconWriter writer;
  EXPECT_EQ(writer.AddPath({}), std::nullopt);
  EXPECT_EQ(writer.AddPath(std::vector<Vertex>(256, Straight(1, 1))),
            std::nullopt);
  EXPECT_EQ(writer.AddPath(std::vector<Vertex>(255, Straight(1, 1))), 0);
  // No style, and no path 1.
  EXPECT_FALSE(writer.AddShape(0, {0}, false));
  ASSERT_EQ(writer.AddSolidStyle(0, 0, 0, 255), 0);
  EXPECT_FALSE(writer.AddShape(0, {1}, false));
  EXPECT_FALSE(writer.AddShape(0, {}, false));
  EXPECT_TRUE(writer.AddShape(0, {0}, false));
}

TEST(FlatIconWriterTest, RoundRect) {
  EXPECT_EQ(FlatIconWriter::RoundRect(2, 2, 62, 62, 0).size(), 4);
  const std::vector<Vertex> rect = FlatIconWriter::RoundRect(2, 2, 62, 62, 10);
  ASSERT_EQ(rect.size(), 8);
  for (const Vertex& vertex : rect) {
    EXPECT_GE(vertex.point.x, 2);
    EXPECT_LE(vertex.point.x, 62);
    EXPECT_GE(vertex.point.y, 2);
    EXPECT_LE(vertex.point.y, 62);
  }
  // The top edge, then the curve of the top right corner.
  EXPECT_EQ(rect[0].point.x, 52);
  EXPECT_EQ(rect[0].point.y, 2);
  EXPECT_GT(rect[0].out.x, 52);
  EXPECT_EQ(rect[1].point.x, 62);
  EXPECT_EQ(rect[1].point.y, 12);
  EXPECT_LT(rect[1].in.y, 12);
}

}  // namespace
}  // namespace haiku
}  // namespace mozc
