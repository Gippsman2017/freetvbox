enum ring_sides { RING_SIDES_ACROSS, RING_SIDES_ALL };

static lv_area_t area_with_ring(const lv_obj_t *object) {
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  const int width = lv_obj_get_style_outline_width(object, 0);
  const int reach = width ? width + lv_obj_get_style_outline_pad(object, 0) : 0;
  if (reach > 0) lv_area_increase(&area, reach, reach);
  return area;
}

static int has_focus_mark(const lv_obj_t *object) {
  const int ringed = lv_obj_get_style_outline_width(object, 0) > 0 &&
    lv_obj_get_style_outline_opa(object, 0) > LV_OPA_TRANSP;
  return ringed || (lv_obj_get_style_bg_opa(object, 0) == LV_OPA_COVER &&
    lv_color_to_u32(lv_obj_get_style_bg_color(object, 0)) == (0xff000000U | COLOUR_PRIMARY));
}

static int pixels_cut(const lv_obj_t *object, enum ring_sides sides) {
  const lv_area_t ring = area_with_ring(object);
  int cut = 0;
  for (lv_obj_t *up = lv_obj_get_parent(object); up; up = lv_obj_get_parent(up)) {
    lv_area_t clip;
    lv_obj_get_coords(up, &clip);
    const int room = lv_obj_has_flag(up, LV_OBJ_FLAG_OVERFLOW_VISIBLE)
      ? lv_obj_get_ext_draw_size(up) : 0;
    lv_area_increase(&clip, room, room);
    cut = LV_MAX(cut, LV_MAX(clip.x1 - ring.x1, ring.x2 - clip.x2));
    if (sides == RING_SIDES_ALL) {
      cut = LV_MAX(cut, LV_MAX(clip.y1 - ring.y1, ring.y2 - clip.y2));
    }
  }
  return cut;
}

static int count_marks(lv_obj_t *object, const char *name, enum ring_sides sides) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  int marks = 0;
  if (lv_obj_get_parent(object) && has_focus_mark(object) && lv_obj_is_visible(object)) {
    const int cut = pixels_cut(object, sides);
    if (cut > 0) fprintf(stderr, "FAIL: %s cuts %d px of a focused item\n", name, cut);
    failures += cut > 0;
    marks++;
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    marks += count_marks(lv_obj_get_child(object, (int32_t)i), name, sides);
  }
  return marks;
}

static int expect_marks_whole(const char *name, enum ring_sides sides) {
  lv_obj_update_layout(lv_screen_active());
  return count_marks(lv_screen_active(), name, sides) + count_marks(lv_layer_top(), name, sides);
}
