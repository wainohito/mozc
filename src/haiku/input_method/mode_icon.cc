// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#include "haiku/input_method/mode_icon.h"

#include <Bitmap.h>
#include <Font.h>
#include <GraphicsDefs.h>
#include <InputServerMethod.h>
#include <InterfaceDefs.h>
#include <Screen.h>
#include <Shape.h>
#include <View.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "haiku/input_method/flat_icon.h"
#include "protocol/commands.pb.h"

// BInputServerMethod::SetIcon(const uchar* icon, const uint8* vectorIcon,
// size_t vectorIconSize) of newer input_servers. It is looked up when the
// add-on is loaded and is null on input_servers that do not have it, so the
// add-on still loads there.
#if defined(__GNUC__) && __GNUC__ >= 3
#if __SIZEOF_SIZE_T__ == 8
#define MOZC_SET_ICON_WITH_VECTOR "_ZN18BInputServerMethod7SetIconEPKhS1_m"
#else
#define MOZC_SET_ICON_WITH_VECTOR "_ZN18BInputServerMethod7SetIconEPKhS1_j"
#endif
extern "C" status_t MozcSetIconWithVector(BInputServerMethod* method,
                                          const uchar* icon,
                                          const uint8* vector_icon,
                                          size_t vector_icon_size)
    __asm__(MOZC_SET_ICON_WITH_VECTOR) __attribute__((weak));
#endif

namespace mozc {
namespace haiku {
namespace {

const char* LabelOf(commands::CompositionMode mode) {
  switch (mode) {
    case commands::HIRAGANA:
      return "あ";
    case commands::FULL_KATAKANA:
      return "ア";
    case commands::FULL_ASCII:
      return "Ａ";
    case commands::HALF_KATAKANA:
      return "ｱ";
    case commands::HALF_ASCII:
      return "_A";
    default:
      return "A";
  }
}

ModeIcon EmptyIcon() {
  ModeIcon icon;
  icon.fill(B_TRANSPARENT_MAGIC_CMAP8);
  return icon;
}

struct Colors {
  rgb_color cap;
  rgb_color text;
};

// A key cap: the accent color while Japanese is input, gray otherwise.
Colors ColorsOf(commands::CompositionMode mode) {
  const bool direct = mode == commands::DIRECT;
  return {
      direct ? tint_color(ui_color(B_PANEL_BACKGROUND_COLOR), B_DARKEN_2_TINT)
             : ui_color(B_KEYBOARD_NAVIGATION_COLOR),
      direct ? ui_color(B_PANEL_TEXT_COLOR) : make_color(255, 255, 255, 255),
  };
}

ModeIcon MakeBitmapIcon(commands::CompositionMode mode) {
  const BRect bounds(0, 0, kModeIconSize - 1, kModeIconSize - 1);
  BBitmap bitmap(bounds, B_BITMAP_ACCEPTS_VIEWS, B_RGBA32);
  if (bitmap.InitCheck() != B_OK) {
    return EmptyIcon();
  }
  BView* view = new BView(bounds, "mode icon", B_FOLLOW_NONE, B_WILL_DRAW);
  bitmap.AddChild(view);
  if (!bitmap.Lock()) {
    return EmptyIcon();
  }

  const Colors colors = ColorsOf(mode);
  view->SetDrawingMode(B_OP_COPY);
  view->SetHighColor(colors.cap);
  view->FillRect(bounds);

  BFont font(be_bold_font);
  const char* label = LabelOf(mode);
  font.SetSize(12);
  // Wide labels (_A) are squeezed into the cap.
  while (font.StringWidth(label) > kModeIconSize - 2 && font.Size() > 7) {
    font.SetSize(font.Size() - 1);
  }
  font_height height;
  font.GetHeight(&height);
  view->SetFont(&font);
  view->SetHighColor(colors.text);
  view->SetLowColor(colors.cap);
  view->SetDrawingMode(B_OP_OVER);
  const float x = (kModeIconSize - font.StringWidth(label)) / 2;
  const float y =
      (kModeIconSize - (height.ascent + height.descent)) / 2 + height.ascent;
  view->DrawString(label, BPoint(x, y));
  view->Sync();

  // Convert to the palette of the input_server icons.
  ModeIcon icon = EmptyIcon();
  BScreen screen;
  const uint8* bits = static_cast<const uint8*>(bitmap.Bits());
  const int32 bytes_per_row = bitmap.BytesPerRow();
  for (int y = 0; y < kModeIconSize; ++y) {
    for (int x = 0; x < kModeIconSize; ++x) {
      const uint8* pixel = bits + y * bytes_per_row + x * 4;  // B, G, R, A
      icon[y * kModeIconSize + x] =
          screen.IndexForColor(pixel[2], pixel[1], pixel[0]);
    }
  }
  bitmap.Unlock();

  // Round the corners of the cap.
  constexpr int kLast = kModeIconSize - 1;
  for (const int index : {0, kLast, kLast * kModeIconSize,
                          kLast * kModeIconSize + kLast}) {
    icon[index] = B_TRANSPARENT_MAGIC_CMAP8;
  }
  return icon;
}

// The vector icon, in the 64x64 icon space.
constexpr float kCapInset = 2;
constexpr float kCapRadius = 10;
// The em of the font, and the most the characters may cover.
constexpr float kEm = 52;
constexpr float kMaxLabelWidth = 54;
constexpr float kMaxLabelHeight = 52;
// Outlines are taken large, so that hinting hardly moves them.
constexpr float kOutlineFontSize = 200;

using Vertex = FlatIconWriter::Vertex;
using Contour = std::vector<Vertex>;

int32 CountChars(const char* utf8) {
  int32 count = 0;
  for (const char* p = utf8; *p != '\0'; ++p) {
    if ((*p & 0xc0) != 0x80) {
      ++count;
    }
  }
  return count;
}

bool HasGlyphs(const BFont& font, const char* label) {
  const int32 count = CountChars(label);
  std::unique_ptr<bool[]> has(new bool[count]);
  // GetGlyphShapes() takes the glyphs of the font itself, without fallbacks.
  font.GetHasGlyphs(label, count, has.get(), false);
  return std::all_of(has.get(), has.get() + count, [](bool b) { return b; });
}

// The bold font, or else a font that has the Japanese characters.
std::optional<BFont> FontFor(const char* label) {
  BFont font(be_bold_font);
  if (HasGlyphs(font, label)) {
    return font;
  }
  const auto try_family = [&](const char* family) {
    for (const uint16 face : {B_BOLD_FACE, B_REGULAR_FACE}) {
      if (font.SetFamilyAndFace(family, face) == B_OK &&
          HasGlyphs(font, label)) {
        return true;
      }
    }
    return false;
  };
  for (const char* family : {"Noto Sans CJK JP", "Noto Sans JP", "VL Gothic",
                             "IPAexGothic", "IPAGothic"}) {
    if (try_family(family)) {
      return font;
    }
  }
  const int32 families = count_font_families();
  for (int32 i = 0; i < families; ++i) {
    font_family family;
    if (get_font_family(i, &family) == B_OK && try_family(family)) {
      return font;
    }
  }
  return std::nullopt;
}

// Collects the contours of a glyph shape from the app_server.
class ContourCollector : public BShapeIterator {
 public:
  ContourCollector(std::vector<Contour>* contours, float x_offset)
      : contours_(contours), x_offset_(x_offset) {}
  ~ContourCollector() override { Finish(); }

  status_t IterateMoveTo(BPoint* point) override {
    Finish();
    current_.push_back(Straight(*point));
    return B_OK;
  }

  status_t IterateLineTo(int32 count, BPoint* points) override {
    for (int32 i = 0; i < count; ++i) {
      current_.push_back(Straight(points[i]));
    }
    return B_OK;
  }

  status_t IterateBezierTo(int32 count, BPoint* points) override {
    for (int32 i = 0; i < count; ++i, points += 3) {
      if (current_.empty()) {
        current_.push_back(Straight(points[2]));
        continue;
      }
      FlatIconWriter::Point control1 = At(points[0]);
      FlatIconWriter::Point control2 = At(points[1]);
      const FlatIconWriter::Point end = At(points[2]);
      if (control1.x == control2.x && control1.y == control2.y) {
        // The app_server gives a quadratic curve (TrueType) as a cubic one
        // with both controls on the quadratic control; make it exact.
        const FlatIconWriter::Point start = current_.back().point;
        const FlatIconWriter::Point q = control1;
        control1 = {start.x + (q.x - start.x) * 2 / 3,
                    start.y + (q.y - start.y) * 2 / 3};
        control2 = {end.x + (q.x - end.x) * 2 / 3,
                    end.y + (q.y - end.y) * 2 / 3};
      }
      current_.back().out = control1;
      current_.push_back(Vertex{end, control2, end});
    }
    return B_OK;
  }

  status_t IterateClose() override {
    Finish();
    return B_OK;
  }

 private:
  FlatIconWriter::Point At(const BPoint& point) const {
    return {point.x + x_offset_, point.y};
  }

  Vertex Straight(const BPoint& point) const {
    const FlatIconWriter::Point p = At(point);
    return Vertex{p, p, p};
  }

  // Every contour of a glyph is closed, whether the shape says so or not.
  void Finish() {
    if (current_.size() > 1) {
      const Vertex& last = current_.back();
      Vertex& first = current_.front();
      if (last.point.x == first.point.x && last.point.y == first.point.y) {
        first.in = last.in;
        current_.pop_back();
      }
    }
    if (current_.size() > 2) {
      contours_->push_back(std::move(current_));
    }
    current_.clear();
  }

  std::vector<Contour>* contours_;
  const float x_offset_;
  Contour current_;
};

// The outlines of the label, in font pixels with the baseline at y = 0.
std::vector<Contour> LabelContours(const char* label) {
  std::vector<Contour> contours;
  std::optional<BFont> font = FontFor(label);
  if (!font.has_value()) {
    return contours;
  }
  font->SetSize(kOutlineFontSize);
  const int32 count = CountChars(label);
  // GetGlyphShapes() fills shapes that the caller allocates.
  std::vector<std::unique_ptr<BShape>> owners;
  std::vector<BShape*> shapes;
  for (int32 i = 0; i < count; ++i) {
    owners.push_back(std::make_unique<BShape>());
    shapes.push_back(owners.back().get());
  }
  std::vector<float> escapements(count, 0);
  font->GetGlyphShapes(label, count, shapes.data());
  font->GetEscapements(label, count, escapements.data());
  float x = 0;
  for (int32 i = 0; i < count; ++i) {
    {
      ContourCollector collector(&contours, x);
      collector.Iterate(shapes[i]);
    }
    x += escapements[i] * kOutlineFontSize;
  }
  return contours;
}

std::vector<uint8_t> MakeVectorIcon(commands::CompositionMode mode) {
  std::vector<Contour> contours = LabelContours(LabelOf(mode));
  if (contours.empty()) {
    return {};
  }

  // Fit the label into the cap and center its ink.
  float left = contours[0][0].point.x, right = left;
  float top = contours[0][0].point.y, bottom = top;
  for (const Contour& contour : contours) {
    for (const Vertex& vertex : contour) {
      for (const FlatIconWriter::Point& p :
           {vertex.point, vertex.in, vertex.out}) {
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        top = std::min(top, p.y);
        bottom = std::max(bottom, p.y);
      }
    }
  }
  float scale = kEm / kOutlineFontSize;
  if (right > left) {
    scale = std::min(scale, kMaxLabelWidth / (right - left));
  }
  if (bottom > top) {
    scale = std::min(scale, kMaxLabelHeight / (bottom - top));
  }
  const float dx = 32 - (left + right) / 2 * scale;
  const float dy = 32 - (top + bottom) / 2 * scale;
  const auto place = [&](FlatIconWriter::Point& p) {
    p.x = p.x * scale + dx;
    p.y = p.y * scale + dy;
  };

  const Colors colors = ColorsOf(mode);
  FlatIconWriter writer;
  const std::optional<int> cap_style = writer.AddSolidStyle(
      colors.cap.red, colors.cap.green, colors.cap.blue, 255);
  const std::optional<int> text_style = writer.AddSolidStyle(
      colors.text.red, colors.text.green, colors.text.blue, 255);
  const std::optional<int> cap = writer.AddPath(FlatIconWriter::RoundRect(
      kCapInset, kCapInset, 64 - kCapInset, 64 - kCapInset, kCapRadius));
  if (!cap_style || !text_style || !cap ||
      !writer.AddShape(*cap_style, {*cap}, true)) {
    return {};
  }
  std::vector<int> label_paths;
  for (Contour& contour : contours) {
    for (Vertex& vertex : contour) {
      place(vertex.point);
      place(vertex.in);
      place(vertex.out);
    }
    const std::optional<int> path = writer.AddPath(contour);
    if (!path) {
      return {};
    }
    label_paths.push_back(*path);
  }
  if (!writer.AddShape(*text_style, label_paths, false)) {
    return {};
  }
  return writer.Build();
}

}  // namespace

ModeIcons MakeModeIcons(commands::CompositionMode mode) {
  return {MakeBitmapIcon(mode), MakeVectorIcon(mode)};
}

status_t SetModeIcons(BInputServerMethod* method, const ModeIcons& icons) {
#ifdef MOZC_SET_ICON_WITH_VECTOR
  if (MozcSetIconWithVector != nullptr && !icons.vector.empty()) {
    return MozcSetIconWithVector(method, icons.bitmap.data(),
                                 icons.vector.data(), icons.vector.size());
  }
#endif
  return method->SetIcon(icons.bitmap.data());
}

}  // namespace haiku
}  // namespace mozc
