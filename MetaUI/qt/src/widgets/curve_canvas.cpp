/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
   Public License. The full license is in the file LICENSE, distributed with
   this software. */
#include "meta_qt/widgets/curve_canvas.hpp"

namespace meta::qt
{

CurveCanvas::CurveCanvas(std::vector<float> &samples,
                         int                 curve_size,
                         float               min_x,
                         float               max_x,
                         float               min_y,
                         float               max_y,
                         QWidget            *parent)
    : QWidget(parent),
      samples_(samples),
      curve_size_(std::max(curve_size, 2)),
      min_x_(min_x),
      max_x_(max_x),
      min_y_(min_y),
      max_y_(max_y)
{
  setMinimumSize(200, 140);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  setFixedHeight(160);
  setMouseTracking(true);

  // bootstrap control points from the current sample buffer,
  // or default to a straight diagonal if the buffer is empty.
  init_control_points();
}

QPointF CurveCanvas::canvas_to_sample(const QPointF &pt, const QRect &r) const
{
  const float nx = float(pt.x() - r.left()) / float(r.width());
  const float ny = float(r.bottom() - pt.y()) / float(r.height());
  return {min_x_ + nx * (max_x_ - min_x_), min_y_ + ny * (max_y_ - min_y_)};
}

void CurveCanvas::clear_interaction_state()
{
  drag_idx_ = -1;
  hovered_idx_ = -1;
  moved_during_drag_ = false;
  unsetCursor();
}

const std::vector<QPointF> &CurveCanvas::control_points() const
{
  return ctrl_;
}

std::vector<float> CurveCanvas::control_points_flat() const
{
  std::vector<float> flat;
  flat.reserve(ctrl_.size() * 2);

  for (const QPointF &pt : ctrl_)
  {
    flat.push_back(static_cast<float>(pt.x()));
    flat.push_back(static_cast<float>(pt.y()));
  }

  return flat;
}

float CurveCanvas::evaluate_at(float x, const std::vector<QPointF> &ctrl) const
{
  const int n = static_cast<int>(ctrl.size());

  if (n == 0) return min_y_;
  if (n == 1) return std::clamp(float(ctrl[0].y()), min_y_, max_y_);

  // find the segment [i, i+1] that contains x.
  int i = 0;
  while (i < n - 2 && ctrl[i + 1].x() < x)
    ++i;

  const float x1 = float(ctrl[i].x());
  const float y1 = float(ctrl[i].y());
  const float x2 = float(ctrl[i + 1].x());
  const float y2 = float(ctrl[i + 1].y());
  const float dx = x2 - x1;

  if (dx <= 1e-6f) return std::clamp(y1, min_y_, max_y_);

  const float t = std::clamp((x - x1) / dx, 0.f, 1.f);

  // non-uniform Catmull-Rom slopes (dy/dx): central difference at interior
  // knots, one-sided secant at endpoints. Reduces to standard Catmull-Rom
  // when control points are uniformly spaced in x, without overshoot on
  // uneven intervals.
  auto slope_at = [&](int idx) -> float
  {
    if (idx <= 0)
    {
      const float d = float(ctrl[1].x() - ctrl[0].x());
      return (d > 1e-6f) ? float(ctrl[1].y() - ctrl[0].y()) / d : 0.f;
    }

    if (idx >= n - 1)
    {
      const float d = float(ctrl[n - 1].x() - ctrl[n - 2].x());
      return (d > 1e-6f) ? float(ctrl[n - 1].y() - ctrl[n - 2].y()) / d : 0.f;
    }

    const float d = float(ctrl[idx + 1].x() - ctrl[idx - 1].x());
    return (d > 1e-6f) ? float(ctrl[idx + 1].y() - ctrl[idx - 1].y()) / d : 0.f;
  };

  const float m1 = slope_at(i) * dx;
  const float m2 = slope_at(i + 1) * dx;

  const float t2 = t * t;
  const float t3 = t2 * t;
  const float h00 = 2.f * t3 - 3.f * t2 + 1.f;
  const float h10 = t3 - 2.f * t2 + t;
  const float h01 = -2.f * t3 + 3.f * t2;
  const float h11 = t3 - t2;

  const float y = h00 * y1 + h10 * m1 + h01 * y2 + h11 * m2;
  return std::clamp(y, min_y_, max_y_);
}

int CurveCanvas::hit_test(const QPoint &pos, const QRect &r) const
{
  for (int i = 0; i < static_cast<int>(ctrl_.size()); ++i)
  {
    const QPointF cp = sample_to_canvas(ctrl_[i].x(), ctrl_[i].y(), r);
    if (QLineF(cp, QPointF(pos)).length() <= hit_r_) return i;
  }
  return -1;
}

void CurveCanvas::init_control_points()
{
  ctrl_.clear();

  // Case 1: empty / single-sample buffer → default identity diagonal.
  if (samples_.size() < 2)
  {
    constexpr int n_boot = 5;
    for (int i = 0; i < n_boot; ++i)
    {
      const float t = float(i) / float(n_boot - 1);
      ctrl_.push_back(
          {min_x_ + t * (max_x_ - min_x_), min_y_ + t * (max_y_ - min_y_)});
    }
    resample(); // buffer was empty — initialize it
    return;
  }

  // Case 2: flat constant buffer → preserve exact constant value without
  // overwriting samples_.
  const float v0 = samples_.front();
  bool        is_flat = true;
  for (float v : samples_)
  {
    if (std::abs(v - v0) > 1e-5f)
    {
      is_flat = false;
      break;
    }
  }

  if (is_flat)
  {
    const float y = std::clamp(v0, min_y_, max_y_);
    ctrl_.push_back({min_x_, y});
    ctrl_.push_back({max_x_, y});
    return;
  }

  // Case 3: non-trivial buffer — greedy error-driven Catmull-Rom fitting.
  // Start with the two endpoints and iteratively insert the sample with the
  // largest reconstruction error until within tolerance or capped at max_ctrl_.
  const int   n = static_cast<int>(samples_.size());
  const int   max_pts = std::min(max_ctrl_, n);
  const float tol = std::max(1e-4f, 1e-3f * (max_y_ - min_y_));

  std::vector<int>  indices = {0, n - 1};
  std::vector<bool> used(static_cast<size_t>(n), false);
  used[0] = true;
  used[n - 1] = true;

  auto rebuild_ctrl = [&]()
  {
    ctrl_.clear();
    ctrl_.reserve(indices.size());

    for (int idx : indices)
    {
      const float t = float(idx) / float(n - 1);
      ctrl_.push_back({min_x_ + t * (max_x_ - min_x_),
                       std::clamp(samples_[idx], min_y_, max_y_)});
    }
  };

  while (static_cast<int>(indices.size()) < max_pts)
  {
    rebuild_ctrl();

    int   best_idx = -1;
    float max_err = 0.f;

    for (int i = 1; i < n - 1; ++i)
    {
      if (used[i]) continue;

      const float x = min_x_ + (max_x_ - min_x_) * float(i) / float(n - 1);
      const float y_ref = std::clamp(samples_[i], min_y_, max_y_);
      const float err = std::abs(evaluate_at(x, ctrl_) - y_ref);

      if (err > max_err)
      {
        max_err = err;
        best_idx = i;
      }
    }

    if (best_idx < 0 || max_err <= tol) break;

    used[best_idx] = true;
    auto it = std::lower_bound(indices.begin(), indices.end(), best_idx);
    indices.insert(it, best_idx);
  }

  rebuild_ctrl();
  // Do NOT call resample() — samples_ is already correct.
}

void CurveCanvas::leaveEvent(QEvent *)
{
  hovered_idx_ = -1;
  update();
}

bool CurveCanvas::matches_samples(const std::vector<QPointF> &pts,
                                  float                       tol) const
{
  if (pts.size() < 2 || samples_.size() < 2) return false;

  std::vector<QPointF> sorted_pts = pts;
  std::stable_sort(sorted_pts.begin(),
                   sorted_pts.end(),
                   [](const QPointF &a, const QPointF &b)
                   { return a.x() < b.x(); });

  const float eps = (tol >= 0.f) ? tol
                                 : std::max(1e-4f, 1e-3f * (max_y_ - min_y_));
  const int   n = static_cast<int>(samples_.size());

  for (int s = 0; s < n; ++s)
  {
    const float x = min_x_ + (max_x_ - min_x_) * float(s) / float(n - 1);
    const float y_eval = evaluate_at(x, sorted_pts);
    const float y_ref = std::clamp(samples_[s], min_y_, max_y_);

    if (std::abs(y_eval - y_ref) > eps) return false;
  }

  return true;
}

bool CurveCanvas::matches_samples_flat(const std::vector<float> &flat,
                                       float                     tol) const
{
  std::vector<QPointF> pts;
  if (!unpack_control_points(flat, pts)) return false;

  return matches_samples(pts, tol);
}

void CurveCanvas::mouseMoveEvent(QMouseEvent *e)
{
  const QRect r = padded_rect();

  if (drag_idx_ >= 0)
  {
    QPointF np = canvas_to_sample(QPointF(e->pos()) + drag_offset_, r);

    // Clamp to domain.
    np.setX(std::clamp(double(np.x()), double(min_x_), double(max_x_)));
    np.setY(std::clamp(double(np.y()), double(min_y_), double(max_y_)));

    // Prevent crossing neighbours on X.
    if (drag_idx_ > 0)
      np.setX(
          std::max(double(np.x()), double(ctrl_[drag_idx_ - 1].x()) + 1e-4));
    if (drag_idx_ < static_cast<int>(ctrl_.size()) - 1)
      np.setX(
          std::min(double(np.x()), double(ctrl_[drag_idx_ + 1].x()) - 1e-4));

    ctrl_[drag_idx_] = np;
    moved_during_drag_ = true;
    resample();
    Q_EMIT curve_changed();
    update();
  }
  else
  {
    const int prev_hover = hovered_idx_;
    hovered_idx_ = hit_test(e->pos(), r);
    if (hovered_idx_ != prev_hover)
    {
      setCursor(hovered_idx_ >= 0 ? Qt::SizeAllCursor : Qt::CrossCursor);
      update();
    }
  }
}

void CurveCanvas::mousePressEvent(QMouseEvent *e)
{
  const QRect r = padded_rect();
  const int   idx = hit_test(e->pos(), r);

  if (e->button() == Qt::LeftButton)
  {
    if (idx >= 0)
    {
      drag_idx_ = idx;
      moved_during_drag_ = false;
      drag_offset_ = sample_to_canvas(ctrl_[idx].x(), ctrl_[idx].y(), r) -
                     QPointF(e->pos());
    }
    else
    {
      // Add a new control point, clamped to domain, and allow immediate drag.
      QPointF np = canvas_to_sample(QPointF(e->pos()), r);
      np.setX(std::clamp(double(np.x()), double(min_x_), double(max_x_)));
      np.setY(std::clamp(double(np.y()), double(min_y_), double(max_y_)));

      auto      it = std::lower_bound(ctrl_.begin(),
                                 ctrl_.end(),
                                 np,
                                 [](const QPointF &a, const QPointF &b)
                                 { return a.x() < b.x(); });
      const int new_idx = static_cast<int>(std::distance(ctrl_.begin(), it));
      ctrl_.insert(it, np);

      drag_idx_ = new_idx;
      drag_offset_ = QPointF(0.0, 0.0);
      moved_during_drag_ = false;

      resample();
      Q_EMIT curve_changed();
      Q_EMIT drag_ended(); // treat new point as a committed edit
      update();
    }
  }
  else if (e->button() == Qt::RightButton)
  {
    if (idx >= 0 && ctrl_.size() > 2)
    {
      ctrl_.erase(ctrl_.begin() + idx);
      hovered_idx_ = -1;
      drag_idx_ = -1;
      moved_during_drag_ = false;

      resample();
      Q_EMIT curve_changed();
      Q_EMIT drag_ended();
      update();
    }
  }
}

void CurveCanvas::mouseReleaseEvent(QMouseEvent *e)
{
  if (e->button() == Qt::LeftButton && drag_idx_ >= 0)
  {
    const bool moved = moved_during_drag_;
    drag_idx_ = -1;
    moved_during_drag_ = false;

    if (moved)
    {
      sort_ctrl();
      resample();
      Q_EMIT drag_ended();
    }

    update();
  }
}

QRect CurveCanvas::padded_rect() const
{
  return rect().adjusted(pad_, pad_, -pad_, -pad_);
}

void CurveCanvas::paintEvent(QPaintEvent *)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);

  if (!isEnabled()) p.setOpacity(0.45);

  const QRect r = rect().adjusted(pad_, pad_, -pad_, -pad_);

  // Background
  p.fillRect(rect(), palette().color(QPalette::Base));

  // Grid
  {
    QPen grid_pen(palette().color(QPalette::Mid), 1, Qt::DotLine);
    p.setPen(grid_pen);
    constexpr int divisions = 4;
    for (int i = 1; i < divisions; ++i)
    {
      int x = r.left() + r.width() * i / divisions;
      int y = r.top() + r.height() * i / divisions;
      p.drawLine(x, r.top(), x, r.bottom());
      p.drawLine(r.left(), y, r.right(), y);
    }
    // Border
    p.drawRect(r);
  }

  // Curve (drawn from resampled buffer)
  if (samples_.size() >= 2)
  {
    QPen curve_pen(palette().color(QPalette::Highlight), 2);
    p.setPen(curve_pen);

    QPainterPath path;
    for (int i = 0; i < static_cast<int>(samples_.size()); ++i)
    {
      const QPointF pt = sample_to_canvas(
          min_x_ + (max_x_ - min_x_) * i / float(samples_.size() - 1),
          samples_[i],
          r);
      if (i == 0)
        path.moveTo(pt);
      else
        path.lineTo(pt);
    }
    p.drawPath(path);
  }

  // Control points
  for (int i = 0; i < static_cast<int>(ctrl_.size()); ++i)
  {
    const QPointF canvas_pt = sample_to_canvas(ctrl_[i].x(), ctrl_[i].y(), r);
    const bool    hovered = isEnabled() && (i == hovered_idx_);
    const bool    dragged = isEnabled() && (i == drag_idx_);

    p.setPen(QPen(palette().color(QPalette::Text), 1));
    p.setBrush(dragged   ? palette().color(QPalette::Highlight)
               : hovered ? palette().color(QPalette::Light)
                         : palette().color(QPalette::Button));
    p.drawEllipse(canvas_pt, point_r_, point_r_);
  }
}

void CurveCanvas::resample()
{
  if (ctrl_.size() < 2) return;

  samples_.assign(curve_size_, 0.f);

  for (int s = 0; s < curve_size_; ++s)
  {
    const float x = min_x_ +
                    (max_x_ - min_x_) * float(s) / float(curve_size_ - 1);
    samples_[s] = evaluate_at(x, ctrl_);
  }
}

void CurveCanvas::reset_to_value()
{
  clear_interaction_state();
  init_control_points();
  update();
}

QPointF CurveCanvas::sample_to_canvas(float x, float y, const QRect &r) const
{
  const float nx = (x - min_x_) / (max_x_ - min_x_);
  const float ny = (y - min_y_) / (max_y_ - min_y_);
  return {r.left() + nx * r.width(), r.bottom() - ny * r.height()}; // Y flipped
}

bool CurveCanvas::set_control_points(const std::vector<QPointF> &pts)
{
  if (pts.size() < 2) return false;

  clear_interaction_state();

  ctrl_.clear();
  ctrl_.reserve(pts.size());

  for (const QPointF &pt : pts)
  {
    ctrl_.push_back(
        {std::clamp(double(pt.x()), double(min_x_), double(max_x_)),
         std::clamp(double(pt.y()), double(min_y_), double(max_y_))});
  }

  sort_ctrl();
  update();
  return true;
}

bool CurveCanvas::set_control_points_flat(const std::vector<float> &flat)
{
  std::vector<QPointF> pts;
  if (!unpack_control_points(flat, pts)) return false;

  return set_control_points(pts);
}

void CurveCanvas::sort_ctrl()
{
  std::stable_sort(ctrl_.begin(),
                   ctrl_.end(),
                   [](const QPointF &a, const QPointF &b)
                   { return a.x() < b.x(); });
}

bool CurveCanvas::unpack_control_points(const std::vector<float> &flat,
                                        std::vector<QPointF>     &out)
{
  if (flat.size() < 4 || (flat.size() % 2) != 0) return false;

  out.clear();
  out.reserve(flat.size() / 2);

  for (size_t i = 0; i < flat.size(); i += 2)
    out.emplace_back(flat[i], flat[i + 1]);

  return true;
}

} // namespace meta::qt
