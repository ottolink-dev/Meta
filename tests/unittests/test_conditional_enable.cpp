/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
   Public License. The full license is in the file LICENSE, distributed with
   this software. */
#include <unordered_map>

#include <gtest/gtest.h>

#include "meta.hpp"
#include "meta_common.hpp"
#include "meta_qt/container_widget.hpp"
#include "meta_qt/designs/industrial/industrial.hpp"
#include "meta_qt/designs/stock/stock.hpp"
#include "meta_qt/ui/control.hpp"
#include "meta_qt/ui/design_registry.hpp"
#ifdef META_ENABLE_GLM_TYPES
#include "meta_qt/widgets/range_bar.hpp"
#endif

namespace
{

using RowMap = std::unordered_map<std::string, meta::qt::MetaWidget *>;

meta::qt::AttributeRowRenderer make_tracking_renderer(const std::string &design,
                                                      RowMap            &rows)
{
  return
      [design, &rows](meta::AbstractAttribute *attr) -> meta::qt::MetaWidget *
  {
    meta::qt::MetaWidget *row = meta::qt::render_row(attr,
                                                     design,
                                                     meta::qt::RowContext{});
    if (row && attr) rows[attr->name()] = row;
    return row;
  };
}

} // namespace

TEST(ConditionalEnableTest, InitialStateAndToggleStock)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("use_feature", false);
  auto                    *dep = container.add("strength", 0.75f);
  dep->metadata().add(meta::keys::ui::widget_type, "SliderFloat");
  dep->metadata().add(meta::keys::constraints::min, 0.f);
  dep->metadata().add(meta::keys::constraints::max, 1.f);
  dep->metadata().add(meta::keys::ui::enabled_by, "use_feature");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);
  ASSERT_TRUE(rows.contains("strength"));

  EXPECT_FALSE(rows["strength"]->isEnabled());

  master->set_value(true);
  EXPECT_TRUE(rows["strength"]->isEnabled());

  master->set_from_any(false);
  EXPECT_FALSE(rows["strength"]->isEnabled());
  EXPECT_FLOAT_EQ(dep->value(), 0.75f);

  delete widget;
}

TEST(ConditionalEnableTest, IndustrialControlsReflectDisabledViaIsLocked)
{
  meta::qt::industrial::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("enabled", false);
  auto                    *slider = container.add("amount", 0.5f);
  slider->metadata().add(meta::keys::ui::widget_type, "SliderFloat");
  slider->metadata().add(meta::keys::constraints::min, 0.f);
  slider->metadata().add(meta::keys::constraints::max, 1.f);
  slider->metadata().add(meta::keys::ui::enabled_by, "enabled");

  auto *text = container.add("label_text", std::string("hello"));
  text->metadata().add(meta::keys::ui::widget_type, "SingleLineText");
  text->metadata().add(meta::keys::ui::enabled_by, "enabled");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "industrial";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("industrial", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  auto *slider_ctrl = rows["amount"]->findChild<meta::qt::ControlBase *>();
  auto *text_ctrl = rows["label_text"]->findChild<meta::qt::ControlBase *>();
  ASSERT_NE(slider_ctrl, nullptr);
  ASSERT_NE(text_ctrl, nullptr);

  EXPECT_FALSE(rows["amount"]->isEnabled());
  EXPECT_TRUE(slider_ctrl->is_locked());
  EXPECT_TRUE(text_ctrl->is_locked());

  master->set_value(true);
  EXPECT_TRUE(rows["amount"]->isEnabled());
  EXPECT_FALSE(slider_ctrl->is_locked());
  EXPECT_FALSE(text_ctrl->is_locked());

  delete widget;
}

TEST(ConditionalEnableTest, ReadOnlyPreservedAcrossDisableAndReenable)
{
  meta::qt::industrial::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("enabled", false);
  auto                    *ro_attr = container.add("readonly_val", 0.25f);
  ro_attr->metadata().add(meta::keys::ui::widget_type, "SliderFloat");
  ro_attr->metadata().add(meta::keys::constraints::min, 0.f);
  ro_attr->metadata().add(meta::keys::constraints::max, 1.f);
  ro_attr->metadata().add(meta::keys::ui::read_only, true);
  ro_attr->metadata().add(meta::keys::ui::enabled_by, "enabled");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "industrial";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("industrial", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  auto *ctrl = rows["readonly_val"]->findChild<meta::qt::ControlBase *>();
  ASSERT_NE(ctrl, nullptr);

  EXPECT_FALSE(rows["readonly_val"]->isEnabled());
  EXPECT_TRUE(ctrl->is_locked());

  master->set_value(true);
  EXPECT_TRUE(rows["readonly_val"]->isEnabled());
  EXPECT_TRUE(ctrl->is_locked());

  delete widget;
}

TEST(ConditionalEnableTest, InvertedEnabledWhen)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *auto_mode = container.add("auto_mode", true);
  auto                    *manual_val = container.add("manual_val", 3.0f);
  manual_val->metadata().add(meta::keys::ui::enabled_by, "auto_mode");
  manual_val->metadata().add(meta::keys::ui::enabled_when, false);

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  EXPECT_FALSE(rows["manual_val"]->isEnabled());

  auto_mode->set_value(false);
  EXPECT_TRUE(rows["manual_val"]->isEnabled());

  delete widget;
}

TEST(ConditionalEnableTest, ChainedDependencies)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *a = container.add("a", false);
  auto                    *b = container.add("b", true);
  auto                    *c = container.add("c", 1.f);

  b->metadata().add(meta::keys::ui::enabled_by, "a");
  c->metadata().add(meta::keys::ui::enabled_by, "b");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  EXPECT_FALSE(rows["b"]->isEnabled());
  EXPECT_FALSE(rows["c"]->isEnabled());

  a->set_value(true);
  EXPECT_TRUE(rows["b"]->isEnabled());
  EXPECT_TRUE(rows["c"]->isEnabled());

  b->set_value(false);
  EXPECT_TRUE(rows["b"]->isEnabled());
  EXPECT_FALSE(rows["c"]->isEnabled());

  delete widget;
}

TEST(ConditionalEnableTest, HiddenMasterAndCrossCategory)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("master", false);
  master->metadata().add(meta::keys::ui::widget_type, "None");
  master->metadata().add(meta::keys::ui::category, "General");

  auto *dep = container.add("dep", 2.f);
  dep->metadata().add(meta::keys::ui::category, "Details");
  dep->metadata().add(meta::keys::ui::enabled_by, "master");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Merged;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);
  EXPECT_FALSE(rows.contains("master"));
  ASSERT_TRUE(rows.contains("dep"));

  EXPECT_FALSE(rows["dep"]->isEnabled());

  master->set_value(true);
  EXPECT_TRUE(rows["dep"]->isEnabled());

  delete widget;
}

TEST(ConditionalEnableTest, SyncWidgetFromModelUpdatesDirectMutations)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("master", true);
  auto                    *dep = container.add("dep", 1.f);
  dep->metadata().add(meta::keys::ui::enabled_by, "master");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);
  EXPECT_TRUE(rows["dep"]->isEnabled());

  // simulate SetAttributeCommand::undo()/redo() bypassing value_changed_event
  master->value() = false;
  widget->sync_widget_from_model();
  EXPECT_FALSE(rows["dep"]->isEnabled());

  delete widget;
}

TEST(ConditionalEnableTest, FailOpenForInvalidConfigurations)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  container.add("not_bool", 42);

  auto *missing = container.add("missing_master", 1.f);
  missing->metadata().add(meta::keys::ui::enabled_by, "does_not_exist");

  auto *wrong_type = container.add("wrong_type_master", 1.f);
  wrong_type->metadata().add(meta::keys::ui::enabled_by, "not_bool");

  auto *self_ref = container.add("self_ref", false);
  self_ref->metadata().add(meta::keys::ui::enabled_by, "self_ref");

  auto *cyc_a = container.add("cyc_a", false);
  auto *cyc_b = container.add("cyc_b", false);
  cyc_a->metadata().add(meta::keys::ui::enabled_by, "cyc_b");
  cyc_b->metadata().add(meta::keys::ui::enabled_by, "cyc_a");

  RowMap                           rows;
  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;
  options.row_renderer = make_tracking_renderer("stock", rows);

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  EXPECT_TRUE(rows["missing_master"]->isEnabled());
  EXPECT_TRUE(rows["wrong_type_master"]->isEnabled());
  EXPECT_TRUE(rows["self_ref"]->isEnabled());
  EXPECT_TRUE(rows["cyc_a"]->isEnabled());
  EXPECT_TRUE(rows["cyc_b"]->isEnabled());

  delete widget;
}

#ifdef META_ENABLE_GLM_TYPES
TEST(ConditionalEnableTest, RangeBarDecouplesActiveFromEnabled)
{
  glm::vec2          value{0.2f, 0.7f};
  meta::qt::RangeBar bar(value, 0.f, 1.f, 2);

  EXPECT_TRUE(bar.is_active());
  bar.setEnabled(false);
  EXPECT_TRUE(bar.is_active());

  bar.set_active(false);
  EXPECT_FALSE(bar.is_active());
  bar.set_value({-1.f, 0.f});
  EXPECT_FLOAT_EQ(value.x, -1.f);
  EXPECT_FLOAT_EQ(value.y, 0.f);
}
#endif

TEST(ConditionalEnableTest, SerializationRoundTripAndStateMode)
{
  meta::AttributeContainer src;
  src.add("master", true);
  auto *dep = src.add("dep", 1.5f);
  dep->metadata().add(meta::keys::ui::enabled_by, "master");
  dep->metadata().add(meta::keys::ui::enabled_when, false);

  nlohmann::json full_json = src.json_to(meta::SerializationMode::full);
  meta::AttributeContainer dst;
  dst.json_from(full_json, meta::SerializationMode::full);

  ASSERT_TRUE(dst.contains("dep"));
  EXPECT_EQ(meta::common::enabled_by(*dst.find("dep")), "master");
  EXPECT_FALSE(meta::common::enabled_when(*dst.find("dep")));

  nlohmann::json state_json = src.json_to(meta::SerializationMode::state);
  dst.json_from(state_json, meta::SerializationMode::state);
  EXPECT_EQ(meta::common::enabled_by(*dst.find("dep")), "master");
  EXPECT_FALSE(meta::common::enabled_when(*dst.find("dep")));
}

TEST(ConditionalEnableTest, TeardownSafety)
{
  meta::qt::stock::register_design();

  meta::AttributeContainer container;
  auto                    *master = container.add("master", false);
  auto                    *dep = container.add("dep", 1.f);
  dep->metadata().add(meta::keys::ui::enabled_by, "master");

  meta::qt::ContainerRenderOptions options;
  options.design = "stock";
  options.category_policy = meta::qt::CategoryPolicy::Flat;

  auto *widget = meta::qt::render(container, options);
  ASSERT_NE(widget, nullptr);

  delete widget;

  // must not dereference deleted row widgets
  master->set_value(true);
  master->set_value(false);
}
