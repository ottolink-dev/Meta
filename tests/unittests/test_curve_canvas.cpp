/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
   Public License. The full license is in the file LICENSE, distributed with
   this software. */
#include <cmath>
#include <vector>

#include <QApplication>
#include <QMouseEvent>
#include <QPushButton>
#include <gtest/gtest.h>

#include "meta.hpp"
#include "meta_qt/designs/stock/stock.hpp"
#include "meta_qt/ui/design_registry.hpp"
#include "meta_qt/widgets/curve_canvas.hpp"

namespace
{

constexpr int kCanvasPad = 8;

QPoint domain_to_pos(const meta::qt::CurveCanvas *canvas,
                     float                        x,
                     float                        y,
                     float                        min_x = 0.f,
                     float                        max_x = 1.f,
                     float                        min_y = 0.f,
                     float                        max_y = 1.f)
{
  const QRect r = canvas->rect().adjusted(kCanvasPad,
                                          kCanvasPad,
                                          -kCanvasPad,
                                          -kCanvasPad);
  const float nx = (x - min_x) / (max_x - min_x);
  const float ny = (y - min_y) / (max_y - min_y);
  return QPoint(static_cast<int>(std::lround(r.left() + nx * r.width())),
                static_cast<int>(std::lround(r.bottom() - ny * r.height())));
}

void send_mouse(QWidget         *w,
                QEvent::Type     type,
                const QPoint    &pos,
                Qt::MouseButton  button,
                Qt::MouseButtons buttons)
{
  QMouseEvent ev(type,
                 QPointF(pos),
                 QPointF(w->mapToGlobal(pos)),
                 button,
                 buttons,
                 Qt::NoModifier);
  QApplication::sendEvent(w, &ev);
}

void expect_points_near(const std::vector<QPointF> &a,
                        const std::vector<QPointF> &b,
                        double                      eps = 1e-4)
{
  ASSERT_EQ(a.size(), b.size());
  for (size_t i = 0; i < a.size(); ++i)
  {
    EXPECT_NEAR(a[i].x(), b[i].x(), eps) << "at index " << i;
    EXPECT_NEAR(a[i].y(), b[i].y(), eps) << "at index " << i;
  }
}

} // namespace

TEST(CurveCanvasTest, SiblingCanvasesStayInExactSync)
{
  meta::qt::stock::register_design();

  std::vector<float> initial(32);
  for (size_t i = 0; i < initial.size(); ++i)
    initial[i] = float(i) / float(initial.size() - 1);

  meta::Attribute<std::vector<float>> attr("curve", initial);
  attr.metadata().add(meta::keys::ui::widget_type, "CurveEditor");
  attr.metadata().add("ui.curve_size", 32);

  meta::qt::MetaWidget *row_a = meta::qt::render_row(&attr,
                                                     "stock",
                                                     meta::qt::RowContext{});
  meta::qt::MetaWidget *row_b = meta::qt::render_row(&attr,
                                                     "stock",
                                                     meta::qt::RowContext{});
  ASSERT_NE(row_a, nullptr);
  ASSERT_NE(row_b, nullptr);

  auto *canvas_a = row_a->findChild<meta::qt::CurveCanvas *>();
  auto *canvas_b = row_b->findChild<meta::qt::CurveCanvas *>();
  ASSERT_NE(canvas_a, nullptr);
  ASSERT_NE(canvas_b, nullptr);

  canvas_a->resize(240, 160);
  canvas_b->resize(240, 160);

  const size_t initial_count = canvas_a->control_points().size();
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());

  // Left-click empty area to add a control point near (0.5, 0.8).
  const QPoint add_pos = domain_to_pos(canvas_a, 0.5f, 0.8f);
  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             add_pos,
             Qt::LeftButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonRelease,
             add_pos,
             Qt::LeftButton,
             Qt::NoButton);

  EXPECT_EQ(canvas_a->control_points().size(), initial_count + 1);
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());
  EXPECT_FALSE(row_a->is_editing());

  // Drag the newly added middle point to (0.5, 0.25).
  const QPoint drag_start = domain_to_pos(
      canvas_a,
      static_cast<float>(canvas_a->control_points()[1].x()),
      static_cast<float>(canvas_a->control_points()[1].y()));
  const QPoint drag_mid = domain_to_pos(canvas_a, 0.5f, 0.45f);
  const QPoint drag_end = domain_to_pos(canvas_a, 0.5f, 0.25f);

  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             drag_start,
             Qt::LeftButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseMove,
             drag_mid,
             Qt::NoButton,
             Qt::LeftButton);

  // Mid-drag: sibling matches and originating canvas is still dragging cleanly.
  EXPECT_EQ(canvas_a->control_points().size(), initial_count + 1);
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());
  EXPECT_TRUE(row_a->is_editing());

  send_mouse(canvas_a,
             QEvent::MouseMove,
             drag_end,
             Qt::NoButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonRelease,
             drag_end,
             Qt::LeftButton,
             Qt::NoButton);

  EXPECT_EQ(canvas_a->control_points().size(), initial_count + 1);
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());
  EXPECT_FALSE(row_a->is_editing());

  // Right-click to delete the middle point.
  const QPoint del_pos = domain_to_pos(
      canvas_a,
      static_cast<float>(canvas_a->control_points()[1].x()),
      static_cast<float>(canvas_a->control_points()[1].y()));
  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             del_pos,
             Qt::RightButton,
             Qt::RightButton);

  EXPECT_EQ(canvas_a->control_points().size(), initial_count);
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());
  EXPECT_FALSE(row_a->is_editing());

  // Add a point again, then click Reset on row_a.
  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             add_pos,
             Qt::LeftButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonRelease,
             add_pos,
             Qt::LeftButton,
             Qt::NoButton);
  ASSERT_EQ(canvas_a->control_points().size(), initial_count + 1);

  auto *reset_btn = row_a->findChild<QPushButton *>();
  ASSERT_NE(reset_btn, nullptr);
  reset_btn->click();

  EXPECT_EQ(canvas_a->control_points().size(), 2u);
  expect_points_near(canvas_a->control_points(), canvas_b->control_points());
  EXPECT_FALSE(row_a->is_editing());

  delete row_a;
  delete row_b;
}

TEST(CurveCanvasTest, ExternalSampleUpdatesReconstructControlPoints)
{
  meta::qt::stock::register_design();

  meta::Attribute<std::vector<float>> attr("curve",
                                           std::vector<float>(64, 0.5f));
  attr.metadata().add(meta::keys::ui::widget_type, "CurveEditor");
  attr.metadata().add("ui.curve_size", 64);

  meta::qt::MetaWidget *row = meta::qt::render_row(&attr,
                                                   "stock",
                                                   meta::qt::RowContext{});
  ASSERT_NE(row, nullptr);

  auto *canvas = row->findChild<meta::qt::CurveCanvas *>();
  ASSERT_NE(canvas, nullptr);

  // Flat constant curve must be preserved, not overwritten with a diagonal.
  for (float v : attr.value())
    EXPECT_NEAR(v, 0.5f, 1e-5f);
  ASSERT_EQ(canvas->control_points().size(), 2u);
  EXPECT_NEAR(canvas->control_points()[0].y(), 0.5, 1e-4);
  EXPECT_NEAR(canvas->control_points()[1].y(), 0.5, 1e-4);

  // External monotonic curve y = x^2 (no local extrema).
  std::vector<float> quad(64);
  for (size_t i = 0; i < quad.size(); ++i)
  {
    const float t = float(i) / float(quad.size() - 1);
    quad[i] = t * t;
  }
  attr.set_value(quad);

  EXPECT_GT(canvas->control_points().size(), 2u);
  EXPECT_TRUE(canvas->matches_samples(canvas->control_points()));

  // External multi-extrema curve (sine wave).
  std::vector<float> wave(64);
  for (size_t i = 0; i < wave.size(); ++i)
  {
    const float t = float(i) / float(wave.size() - 1);
    wave[i] = 0.5f + 0.4f * std::sin(2.f * 3.14159265f * t);
  }
  attr.set_value(wave);

  EXPECT_GT(canvas->control_points().size(), 3u);
  EXPECT_TRUE(canvas->matches_samples(canvas->control_points()));

  delete row;
}

TEST(CurveCanvasTest, StatePersistsAcrossRecreateAndJsonRoundTrip)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer src;
  std::vector<float>       initial(32);
  for (size_t i = 0; i < initial.size(); ++i)
    initial[i] = float(i) / float(initial.size() - 1);

  auto *attr = src.add("curve", initial);
  attr->metadata().add(meta::keys::ui::widget_type, "CurveEditor");
  attr->metadata().add("ui.curve_size", 32);

  meta::qt::MetaWidget *row_a = meta::qt::render_row(attr,
                                                     "stock",
                                                     meta::qt::RowContext{});
  ASSERT_NE(row_a, nullptr);
  auto *canvas_a = row_a->findChild<meta::qt::CurveCanvas *>();
  ASSERT_NE(canvas_a, nullptr);
  canvas_a->resize(240, 160);

  // Add two custom points.
  const QPoint p1 = domain_to_pos(canvas_a, 0.3f, 0.7f);
  const QPoint p2 = domain_to_pos(canvas_a, 0.7f, 0.2f);
  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             p1,
             Qt::LeftButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonRelease,
             p1,
             Qt::LeftButton,
             Qt::NoButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonPress,
             p2,
             Qt::LeftButton,
             Qt::LeftButton);
  send_mouse(canvas_a,
             QEvent::MouseButtonRelease,
             p2,
             Qt::LeftButton,
             Qt::NoButton);

  const std::vector<QPointF> expected_pts = canvas_a->control_points();
  ASSERT_EQ(expected_pts.size(), 4u);
  ASSERT_TRUE(attr->state().contains(meta::keys::state::curve_control_points));

  delete row_a;

  // Recreate widget from the same attribute: exact control points restored.
  meta::qt::MetaWidget *row_b = meta::qt::render_row(attr,
                                                     "stock",
                                                     meta::qt::RowContext{});
  ASSERT_NE(row_b, nullptr);
  auto *canvas_b = row_b->findChild<meta::qt::CurveCanvas *>();
  ASSERT_NE(canvas_b, nullptr);
  expect_points_near(canvas_b->control_points(), expected_pts);
  delete row_b;

  // JSON round-trip of container (value + state).
  const nlohmann::json     j = src.json_to();
  meta::AttributeContainer dst;
  auto                    *dst_attr = dst.add("curve", initial);
  dst_attr->metadata().add(meta::keys::ui::widget_type, "CurveEditor");
  dst_attr->metadata().add("ui.curve_size", 32);
  dst.json_from(j);

  meta::qt::MetaWidget *row_c = meta::qt::render_row(dst_attr,
                                                     "stock",
                                                     meta::qt::RowContext{});
  ASSERT_NE(row_c, nullptr);
  auto *canvas_c = row_c->findChild<meta::qt::CurveCanvas *>();
  ASSERT_NE(canvas_c, nullptr);
  expect_points_near(canvas_c->control_points(), expected_pts);

  // If samples are overwritten externally, stale state must be ignored.
  dst_attr->set_value(std::vector<float>(32, 0.25f));
  ASSERT_EQ(canvas_c->control_points().size(), 2u);
  EXPECT_NEAR(canvas_c->control_points()[0].y(), 0.25, 1e-4);
  EXPECT_NEAR(canvas_c->control_points()[1].y(), 0.25, 1e-4);

  delete row_c;
}
