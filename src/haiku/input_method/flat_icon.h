// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#ifndef MOZC_HAIKU_INPUT_METHOD_FLAT_ICON_H_
#define MOZC_HAIKU_INPUT_METHOD_FLAT_ICON_H_

#include <cstdint>
#include <optional>
#include <vector>

namespace mozc {
namespace haiku {

// Writes vector icons in the flat icon format (HVIF), which Haiku draws
// sharply at any size. Coordinates are in the 64x64 icon space.
class FlatIconWriter {
 public:
  struct Point {
    float x;
    float y;
  };
  // A point of a path with the control points of the curves that come in to
  // it and go out of it; both are the point itself for straight lines.
  struct Vertex {
    Point point;
    Point in;
    Point out;
  };

  // Each returns the index to refer to, or std::nullopt when the format
  // cannot hold one more (255 items, 255 points in a path).
  std::optional<int> AddSolidStyle(uint8_t red, uint8_t green, uint8_t blue,
                                   uint8_t alpha);
  std::optional<int> AddPath(const std::vector<Vertex>& vertices);
  // Paths are closed and filled with the non-zero rule.
  bool AddShape(int style, const std::vector<int>& paths, bool hinting);

  std::vector<uint8_t> Build() const;

  // A rectangle with rounded corners, made of straight lines and curves.
  static std::vector<Vertex> RoundRect(float left, float top, float right,
                                       float bottom, float radius);

 private:
  struct Shape {
    int style;
    std::vector<int> paths;
    bool hinting;
  };

  std::vector<std::vector<uint8_t>> styles_;
  std::vector<std::vector<uint8_t>> paths_;
  std::vector<Shape> shapes_;
};

}  // namespace haiku
}  // namespace mozc

#endif  // MOZC_HAIKU_INPUT_METHOD_FLAT_ICON_H_
