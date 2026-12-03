// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#include "haiku/input_method/flat_icon.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace mozc {
namespace haiku {
namespace {

// From src/libs/icon/flat_icon/FlatIconFormat.h of Haiku.
constexpr uint8_t kStyleSolidColor = 1;
constexpr uint8_t kStyleSolidColorNoAlpha = 3;
constexpr uint8_t kShapePathSource = 10;
constexpr uint8_t kPathClosed = 1 << 1;
constexpr uint8_t kPathNoCurves = 1 << 3;
constexpr uint8_t kShapeHinting = 1 << 2;
constexpr size_t kMaxItems = 255;

// Whole numbers from -32 to 95 take one byte, anything else two, in steps of
// 1/102 from -128 to 192 (write_coord() of Haiku).
void WriteCoord(std::vector<uint8_t>& out, float coord) {
  coord = std::clamp(coord, -128.0f, 192.0f);
  if (coord == std::floor(coord) && coord >= -32 && coord <= 95) {
    out.push_back(static_cast<uint8_t>(coord + 32));
    return;
  }
  const uint16_t value =
      static_cast<uint16_t>(std::lround((coord + 128) * 102)) | 0x8000;
  out.push_back(value >> 8);
  out.push_back(value & 0xff);
}

void WritePoint(std::vector<uint8_t>& out, const FlatIconWriter::Point& p) {
  WriteCoord(out, p.x);
  WriteCoord(out, p.y);
}

bool Same(const FlatIconWriter::Point& a, const FlatIconWriter::Point& b) {
  return a.x == b.x && a.y == b.y;
}

}  // namespace

std::optional<int> FlatIconWriter::AddSolidStyle(uint8_t red, uint8_t green,
                                                 uint8_t blue, uint8_t alpha) {
  if (styles_.size() >= kMaxItems) {
    return std::nullopt;
  }
  if (alpha == 255) {
    styles_.push_back({kStyleSolidColorNoAlpha, red, green, blue});
  } else {
    styles_.push_back({kStyleSolidColor, red, green, blue, alpha});
  }
  return static_cast<int>(styles_.size() - 1);
}

std::optional<int> FlatIconWriter::AddPath(
    const std::vector<Vertex>& vertices) {
  if (paths_.size() >= kMaxItems || vertices.empty() ||
      vertices.size() > kMaxItems) {
    return std::nullopt;
  }
  const bool curves =
      std::any_of(vertices.begin(), vertices.end(), [](const Vertex& v) {
        return !Same(v.in, v.point) || !Same(v.out, v.point);
      });
  std::vector<uint8_t> path;
  path.push_back(kPathClosed | (curves ? 0 : kPathNoCurves));
  path.push_back(static_cast<uint8_t>(vertices.size()));
  for (const Vertex& vertex : vertices) {
    WritePoint(path, vertex.point);
    if (curves) {
      WritePoint(path, vertex.in);
      WritePoint(path, vertex.out);
    }
  }
  paths_.push_back(std::move(path));
  return static_cast<int>(paths_.size() - 1);
}

bool FlatIconWriter::AddShape(int style, const std::vector<int>& paths,
                              bool hinting) {
  if (shapes_.size() >= kMaxItems || paths.empty() ||
      paths.size() > kMaxItems || style < 0 || style >= styles_.size()) {
    return false;
  }
  for (const int path : paths) {
    if (path < 0 || path >= paths_.size()) {
      return false;
    }
  }
  shapes_.push_back({style, paths, hinting});
  return true;
}

std::vector<uint8_t> FlatIconWriter::Build() const {
  std::vector<uint8_t> out = {'n', 'c', 'i', 'f'};  // 'ficn', little endian
  out.push_back(styles_.size());
  for (const auto& style : styles_) {
    out.insert(out.end(), style.begin(), style.end());
  }
  out.push_back(paths_.size());
  for (const auto& path : paths_) {
    out.insert(out.end(), path.begin(), path.end());
  }
  out.push_back(shapes_.size());
  for (const Shape& shape : shapes_) {
    out.push_back(kShapePathSource);
    out.push_back(shape.style);
    out.push_back(shape.paths.size());
    for (const int path : shape.paths) {
      out.push_back(path);
    }
    out.push_back(shape.hinting ? kShapeHinting : 0);
  }
  return out;
}

std::vector<FlatIconWriter::Vertex> FlatIconWriter::RoundRect(
    float left, float top, float right, float bottom, float radius) {
  // The control points of a quarter circle drawn as a cubic curve.
  const float k = radius * 0.5523f;
  const auto straight = [](float x, float y) {
    return Vertex{{x, y}, {x, y}, {x, y}};
  };
  const auto into = [](float x, float y, float in_x, float in_y) {
    return Vertex{{x, y}, {in_x, in_y}, {x, y}};
  };
  const auto out_of = [](float x, float y, float out_x, float out_y) {
    return Vertex{{x, y}, {x, y}, {out_x, out_y}};
  };
  if (radius <= 0) {
    return {straight(left, top), straight(right, top), straight(right, bottom),
            straight(left, bottom)};
  }
  return {
      out_of(right - radius, top, right - radius + k, top),
      into(right, top + radius, right, top + radius - k),
      out_of(right, bottom - radius, right, bottom - radius + k),
      into(right - radius, bottom, right - radius + k, bottom),
      out_of(left + radius, bottom, left + radius - k, bottom),
      into(left, bottom - radius, left, bottom - radius + k),
      out_of(left, top + radius, left, top + radius - k),
      into(left + radius, top, left + radius - k, top),
  };
}

}  // namespace haiku
}  // namespace mozc
