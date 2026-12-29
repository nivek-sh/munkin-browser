// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_COLOR_FIELD_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_COLOR_FIELD_H_

#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

namespace munkin {

class ColorDot;

// Shows colors as dots to drag: from side to side changes their hue, and
// from top to bottom, their saturation. The brightness is of the whole field.
class ColorField : public views::View {
  METADATA_HEADER(ColorField, views::View)

 public:
  class Delegate {
   public:
    // `is_dragging` if it's going to change again soon.
    virtual void OnColorChanged(size_t index,
                                SkColor color,
                                bool is_dragging) = 0;
    virtual void OnColorSelected(size_t index) = 0;
    // The first one, when there's none.
    virtual void OnColorAdded(SkColor color) = 0;
    virtual void OnColorRemoved(size_t index) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  explicit ColorField(Delegate* delegate);
  ~ColorField() override;

  void SetColors(const std::vector<SkColor>& colors, size_t selected);

  // The brightness of the selected color, from 0 to 1.
  float GetBrightness() const;
  void SetBrightness(float brightness, bool is_dragging);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseCaptureLost() override;
  void OnGestureEvent(ui::GestureEvent* event) override;
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  friend class ColorDot;

  // Its hue and saturation stay when the color has none, like black.
  struct Color {
    SkColor color;
    float hue;
    float saturation;
    float brightness;
  };

  // Where the centers of the dots can be.
  gfx::Rect GetFieldBounds() const;
  void MoveTo(const gfx::Point& point, bool is_dragging);
  void MoveBy(float hue, float saturation);
  void Update(bool is_dragging);
  void EndDrag();

  const raw_ref<Delegate> delegate_;
  std::vector<Color> colors_;
  std::vector<raw_ptr<ColorDot>> dots_;
  size_t selected_ = 0;
  bool is_dragging_ = false;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_COLOR_FIELD_H_
