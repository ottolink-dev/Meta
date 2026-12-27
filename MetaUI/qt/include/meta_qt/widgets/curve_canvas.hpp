/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
   Public License. The full license is in the file LICENSE, distributed with
   this software. */
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

namespace meta::qt
{

// ---------------------------------------------------------------------------
// WidgetRenderer<std::vector<float>>
//
// widget_type: "CurveEditor" (default)
//
// The attribute value is treated as a uniformly-sampled lookup table in
// [min_y, max_y] over the domain [min_x, max_x], with `curve_size` samples.
// Internally the widget works with Catmull-Rom control points and resamples
// on every change.
//
// Metadata:
//   "curve_size"  int    output sample count               (default 256)
//   "min_x"       float  left edge of the domain           (default 0.f)
//   "max_x"       float  right edge of the domain          (default 1.f)
//   "min_y"       float  bottom of the value range         (default 0.f)
//   "max_y"       float  top of the value range            (default 1.f)
//   "label"       std::string  label shown above the canvas
//
// Mouse interactions:
//   Left-click empty area   → add control point
//   Left-drag point         → move point (clamped to domain)
//   Right-click point       → delete point (minimum 2 points kept)
// ---------------------------------------------------------------------------

class CurveCanvas : public QWidget
{
  Q_OBJECT

public:
  CurveCanvas(std::vector<float> &samples,
              int                 curve_size,
              float               min_x,
              float               max_x,
              float               min_y,
              float               max_y,
              QWidget            *parent = nullptr);

  // re-bootstrap control points from the current sample buffer.
  // call after externally modifying the value (e.g. Reset button).
  void reset_to_value();

  // --- Control points accessors and syncing

  const std::vector<QPointF> &control_points() const;
  std::vector<float>          control_points_flat() const;

  bool set_control_points(const std::vector<QPointF> &pts);
  bool set_control_points_flat(const std::vector<float> &flat);

  bool matches_samples(const std::vector<QPointF> &pts, float tol = -1.f) const;
  bool matches_samples_flat(const std::vector<float> &flat,
                            float                     tol = -1.f) const;

Q_SIGNALS:
  void curve_changed();
  void drag_ended();

protected:
  void leaveEvent(QEvent *) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void paintEvent(QPaintEvent *) override;

private:
  // --- Geometry helpers

  QRect padded_rect() const;

  // map a domain point (x in [min_x,max_x], y in [min_y,max_y]) → canvas px.
  QPointF sample_to_canvas(float x, float y, const QRect &r) const;

  // map canvas px → domain point.
  QPointF canvas_to_sample(const QPointF &pt, const QRect &r) const;

  // returns the index of the first control point within
  // hit_this->style.border_radius() of pos, or -1 if none.
  int hit_test(const QPoint &pos, const QRect &r) const;

  // --- Control point helpers

  // bootstrap from the current sample buffer using 5 evenly-spaced points.
  void init_control_points();
  void sort_ctrl();

  // --- Catmull-Rom resampling

  // evaluate a sorted control-point list at domain position x using
  // non-uniform Catmull-Rom (cubic Hermite with central-difference slopes).
  float evaluate_at(float x, const std::vector<QPointF> &ctrl) const;

  // unpack flat [x0, y0, x1, y1, ...] into control points.
  static bool unpack_control_points(const std::vector<float> &flat,
                                    std::vector<QPointF>     &out);

  void resample();
  void clear_interaction_state();

  // --- Members

  std::vector<float> &samples_;
  int                 curve_size_;
  float               min_x_, max_x_, min_y_, max_y_;

  std::vector<QPointF> ctrl_;

  int     drag_idx_ = -1;
  int     hovered_idx_ = -1;
  bool    moved_during_drag_ = false;
  QPointF drag_offset_;

  static constexpr int   pad_ = 8;       // canvas padding in px
  static constexpr int   max_ctrl_ = 32; // max control points from bootstrap
  static constexpr float point_r_ =
      5.f; // control point this->style.border_radius()
  static constexpr float hit_r_ = 8.f; // hit-test this->style.border_radius()
};

} // namespace meta::qt
