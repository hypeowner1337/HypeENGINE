/* Win32 tool presentation and interaction. Included only by win32_main.c;
 * portable edits/validation/Undo live in solid_tools.c and geometry_tools.c. */
static bool window_number(HWND h, float *value) {
  wchar_t w[96];
  char s[256];
  GetWindowTextW(h, w, 96);
  return wide_to_utf8(w, s, sizeof s) && level_parse_float(s, value);
}
static void window_value(HWND h, float value) {
  wchar_t s[64];
  swprintf(s, 64, L"%.7g", (double)value);
  SetWindowTextW(h, s);
}
static const wchar_t *button_help(int id) {
  switch (id) {
  case C_MOVE:
    return L"W: move selected objects. Ctrl+click adds/removes selection. F frames selection.";
  case C_SCALE:
    return L"E: scale with XYZ axes or the corner handles in an orthographic view.";
  case C_ROTATE:
    return L"R: rotate actual convex geometry, not a bounding box. Choose axis/angle below. Shift: "
           L"free-angle drag.";
  case C_BLOCK:
    return L"B: draw a block in Top, Front or Side. The Inspector sets exact size.";
  case C_CLIP:
    return L"Shift+X: draw a cutting line in an orthographic view, then Enter. Both resulting brushes are "
           L"closed convex solids.";
  case C_VERTEX:
    return L"Shift+V: vertex/edge editing. Ctrl+click adds vertices. Drag in a view plane; invalid/interior "
           L"vertices are rejected.";
  case C_FACE:
    return L"Shift+A: click one face. Set its own material and UV scale, offset, rotation, Fit or Align to "
           L"World in the Inspector.";
  case C_CYLINDER:
    return L"Create a cylinder with 3-32 sides, XYZ axis and dimensions. Rendering and Xbox collision use "
           L"its real sides.";
  case C_BEVEL:
    return L"Round ALL edges of selected BOX world brushes. Radius + segments. Baked convex result; one "
           L"Undo. 1 segment = chamfer.";
  case C_HOLLOW:
    return L"Ctrl+H: replace selected box volumes with six editable walls. Positive thickness inward; "
           L"negative outward.";
  case C_ADD_RAMP:
    return L"Shift+R: create a ramp. The Inspector chooses uphill direction; W/E move and resize.";
  case C_SCULPT_RADIUS:
    return L"Heightfield radius brush: hover over an existing surface. Green vertices inside the circle move "
           L"together. Drag vertically; one Undo per stroke.";
  case C_SCULPT:
  case C_SCULPT_POINT:
    return L"H / Original point edit: drag a yellow vertex up/down. Hold Shift at mouse-down for a wider "
           L"patch.";
  case C_DISPLACE:
    return L"Convert selected box/ramp tops to a 5x5 heightfield. Only up/down (Y); not wall sculpting or "
           L"overhangs.";
  case C_SUBDIVIDE:
    return L"V: smooth and double selected displacement resolution: 5x5 -> 9x9 -> 17x17. Existing outer "
           L"boundary is preserved.";
  case C_SMOOTH:
    return L"Smooth selected displacement interiors at the current resolution, keeping their boundary fixed.";
  case C_ASSETS:
    return L"Thumbnail Asset Browser. Search map materials or open a folder, import an image and apply it to "
           L"selection / current face.";
  case C_IMPORT_TEX:
    return L"Ctrl+I: import PNG/JPEG/BMP/TIFF/GIF as a 64x64 console texture. Save/F6 copies its dependency.";
  case C_IMPORT_SKY:
    return L"Ctrl+Shift+I: import a 2:1 equirectangular panoramic sky, not a cube cross.";
  case C_GRID_DOWN:
    return L"[: halve the existing grid step. This is the same grid used by mouse movement and keyboard "
           L"nudging.";
  case C_GRID_UP:
    return L"]: double the existing grid step.";
  case C_SNAP:
    return L"G: toggle Snap to Grid. Applies to existing tools; no separate snap system.";
  case C_CUT:
    return L"C: editor-only Cutaway above Work Y + 3.2m. OFF by default. It never removes geometry from the "
           L"map.";
  case C_FACE_FIT:
    return L"Fit this face to one texture tile. Scale and offset are calculated and stored in the map.";
  case C_FACE_WORLD:
    return L"Align to World: shared planar metre-based UVs, scale 1, offset 0, rotation 0. One tile = 3m.";
  case C_GROUP_GEOMETRY:
  case C_GROUP_LIGHTS:
  case C_GROUP_GAMEPLAY:
  case C_GROUP_HELPERS:
    return L"VisGroups type filter: editor-only visibility and picking. Does not disable game geometry, "
           L"lights, entities or collision.";
  case C_VALIDATE:
    return L"F5: shared schema, assets, collision grid and engine mesh-budget validation; not a console "
           L"performance benchmark.";
  case C_SAVE:
    return L"Ctrl+S: atomic map save with .bak. New features require the matching 0.5+ XEX once, then "
           L"map/asset edits are data-only.";
  default:
    return L"PANELKA authoring tool. See Help > Controls and docs/EDITOR.md.";
  }
}
static void tooltip_rect(int id, RECT rect) {
  if (!A.tooltip)
    return;
  TOOLINFOW t = {.cbSize = sizeof t,
                 .uFlags = TTF_SUBCLASS,
                 .hwnd = A.window,
                 .uId = (UINT_PTR)id,
                 .rect = rect,
                 .lpszText = (wchar_t *)button_help(id)};
  SendMessageW(A.tooltip, TTM_ADDTOOLW, 0, (LPARAM)&t);
}
static void paint_ribbon(HDC dc) {
  add_button(dc, 16, 66, 118, 31, C_GEOMETRY_TAB, L"Geometry", A.category == 0, false);
  add_button(dc, 142, 66, 106, 31, C_SCULPT_TAB, L"Sculpt", A.category == 1, false);
  add_button(dc, 256, 66, 118, 31, C_MATERIAL_TAB, L"Materials", A.category == 2, false);
  text(dc, A.small, 390, 66, 38, 31, COL_MUTED, L"Grid");
  add_button(dc, 426, 66, 32, 31, C_GRID_DOWN, L"-", false, false);
  wchar_t step[48];
  swprintf(step, 48, L"%.3g m", (double)A.doc.grid);
  text(dc, A.mono, 465, 66, 69, 31, COL_TEXT, step);
  add_button(dc, 535, 66, 32, 31, C_GRID_UP, L"+", false, false);
  add_button(dc, 575, 66, 90, 31, C_SNAP, A.doc.snap ? L"Snap ON" : L"Snap OFF", A.doc.snap, false);
  add_button(dc, 673, 66, 144, 31, C_CUT, A.cutaway ? L"Cutaway ON" : L"Cutaway OFF", A.cutaway, false);
  add_button(dc, A.width - 275, 66, 133, 31, C_VALIDATE, L"F5  Validate", false, false);
  add_button(dc, A.width - 132, 66, 114, 31, C_SAVE, L"Ctrl S  Save", false, true);
  if (A.category == 0) {
    static const struct {
      int id, width, tool;
      const wchar_t *label;
    } buttons[] = {{C_MOVE, 83, TOOL_MOVE, L"W Move"},
                   {C_SCALE, 83, TOOL_SCALE, L"E Scale"},
                   {C_ROTATE, 92, TOOL_ROTATE, L"R Rotate"},
                   {C_BLOCK, 80, TOOL_BLOCK, L"B Block"},
                   {C_CLIP, 64, TOOL_CLIP, L"Clip"},
                   {C_VERTEX, 80, TOOL_VERTEX, L"Vertex"},
                   {C_ADD_RAMP, 68, -1, L"Ramp"},
                   {C_CYLINDER, 88, -1, L"Cylinder"},
                   {C_BEVEL, 73, -1, L"Bevel"},
                   {C_HOLLOW, 75, -1, L"Hollow"},
                   {C_ROOM, 65, -1, L"Room"},
                   {C_ENTITY_MENU, 86, -1, L"Entity +"}};
    int x = 16;
    for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; i++) {
      add_button(dc, x, 105, buttons[i].width, 30, buttons[i].id, buttons[i].label, A.tool == buttons[i].tool,
                 false);
      x += buttons[i].width + 6;
    }
  } else if (A.category == 1) {
    add_button(dc, 16, 105, 114, 30, C_SCULPT_RADIUS, L"Radius Brush", A.radius_brush, false);
    add_button(dc, 138, 105, 104, 30, C_SCULPT_POINT, L"Point Edit", !A.radius_brush, false);
    add_button(dc, 258, 105, 135, 30, C_DISPLACE, L"Create Grid", false, false);
    add_button(dc, 401, 105, 145, 30, C_SUBDIVIDE, L"V  Subdivide", false, false);
    add_button(dc, 554, 105, 116, 30, C_SMOOTH, L"Smooth All", false, false);
    text(dc, A.small, 690, 105, A.width - 710, 30, COL_MUTED,
         L"Existing surface / Y up-down / one Undo per stroke");
  } else {
    add_button(dc, 16, 105, 140, 30, C_FACE, L"Shift+A  Face", A.tool == TOOL_FACE, false);
    add_button(dc, 164, 105, 151, 30, C_ASSETS, L"Asset Browser", false, false);
    add_button(dc, 323, 105, 142, 30, C_IMPORT_TEX, L"Import Texture", false, false);
    add_button(dc, 473, 105, 114, 30, C_IMPORT_SKY, L"Import Sky", false, false);
    add_button(dc, 603, 105, 84, 30, C_FACE_FIT, L"Fit", false, false);
    add_button(dc, 695, 105, 150, 30, C_FACE_WORLD, L"Align to World", false, false);
  }
  if (A.tool == TOOL_ROTATE) {
    text(dc, A.small, 16, 143, 50, 26, COL_MUTED, L"Axis");
    text(dc, A.small, 190, 143, 78, 26, COL_MUTED, L"Angle / step");
    add_button(dc, 356, 142, 119, 28, C_ROTATE_APPLY, L"Rotate once", false, false);
    text(dc, A.small, 490, 143, A.width - 510, 26, COL_MUTED,
         L"Drag horizontally: snapped angle. Hold Shift: free angle. Solid world brushes + entities.");
  } else if (A.tool == TOOL_CLIP) {
    text(dc, A.small, 16, 143, 45, 26, COL_MUTED, L"Keep");
    add_button(dc, 253, 142, 142, 28, C_CLIP_APPLY, L"Enter  Apply Clip", A.clip_ready, false);
    text(dc, A.small, 412, 143, A.width - 432, 26, COL_MUTED,
         L"Select world brushes; draw a plane line in Top / Front / Side. Esc cancels. Convex only.");
  } else if (A.tool == TOOL_SCULPT) {
    if (A.radius_brush) {
      text(dc, A.small, 16, 143, 70, 26, COL_MUTED, L"Radius (m)");
      add_button(dc, 155, 142, 30, 28, C_RADIUS_DOWN, L"-", false, false);
      add_button(dc, 191, 142, 30, 28, C_RADIUS_UP, L"+", false, false);
      text(dc, A.small, 242, 143, 65, 26, COL_MUTED, L"Strength");
      text(dc, A.small, 409, 143, 48, 26, COL_MUTED, L"Mode");
      text(dc, A.small, 655, 143, A.width - 675, 26, COL_MUTED,
           L"Drag up/down; Ctrl+Wheel: radius. Flatten target = initial hit Y.");
    } else
      text(dc, A.font, 16, 143, A.width - 32, 26, COL_MUTED,
           L"Point Edit: drag a yellow vertex up/down. Shift at mouse-down: wider patch. Existing point "
           L"editing and Subdivide are preserved.");
  } else if (A.tool == TOOL_FACE)
    text(dc, A.font, 16, 143, A.width - 32, 26, COL_MUTED,
         L"Click a face in any view. The right Inspector edits only that face: material, UV scale / offset / "
         L"rotation, Fit, Align to World.");
  else if (A.tool == TOOL_VERTEX)
    text(dc, A.font, 16, 143, A.width - 32, 26, COL_MUTED,
         L"Click a vertex or an edge midpoint. Ctrl+click adds/removes. Drag in the active view plane. A "
         L"rejected deformation cancels that drag.");
  else
    text(dc, A.small, 16, 143, A.width - 32, 26, COL_MUTED,
         L"Hover a button for help. R Rotate / Shift+R Ramp / Shift+A Face / Shift+X Clip / Shift+V Vertex. "
         L"Create menu contains more building tools.");
  line(dc, 0, 176, A.width, 176, COL_BORDER);
}
static void paint_inspector(HDC dc) {
  if (lighting_inspector(dc)) return;
  int px = A.width - A.right + 10, inner = A.right - 30, col = (inner - 12) / 3;
  RECT rp = {A.width - A.right, 180, A.width, A.height - 45};
  fill(dc, rp, COL_PANEL);
  text(dc, A.bold, px, 184, inner, 25, COL_TEXT,
       A.tool == TOOL_FACE ? L"FACE EDIT / UV MAPPING" : L"INSPECTOR");
  if (A.tool == TOOL_FACE) {
    wchar_t label[120];
    swprintf(label, 120, L"Brush #%u / Face %d", A.face_id, A.face_index);
    text(dc, A.small, px, iy(209), inner, 24, COL_ACCENT, A.face_id ? label : L"Click a face in a viewport");
    text(dc, A.small, px, iy(244), inner, 20, COL_MUTED, L"FACE MATERIAL");
    text(dc, A.bold, px, iy(315), inner, 24, COL_TEXT, L"UV / TEXTURE MAPPING");
    const wchar_t *labels[] = {L"Scale U", L"Scale V", L"Offset U (px)", L"Offset V (px)",
                               L"Rotation (degrees)"};
    for (int i = 0; i < 4; i++)
      text(dc, A.small, px + (i % 2) * (inner + 8) / 2, iy(i < 2 ? 350 : 414), (inner - 8) / 2, 20, COL_MUTED,
           labels[i]);
    text(dc, A.small, px, iy(480), inner, 20, COL_MUTED, labels[4]);
    add_button(dc, px, iy(553), (inner - 8) / 2, 29, C_FACE_FIT, L"Fit", false, false);
    add_button(dc, px + (inner + 8) / 2, iy(553), (inner - 8) / 2, 29, C_FACE_WORLD, L"World", false, false);
    add_button(dc, px, iy(596), inner, 29, C_ASSETS, L"Browse Materials...", false, false);
    text(dc, A.small, px, iy(640), inner, 20, COL_MUTED, L"1 tile = 3m at scale 1. Offset in pixels.");
    text(dc, A.small, px, iy(665), inner, 20, COL_MUTED,
         L"Apply enables explicit UVs. Fit / World apply now.");
    return;
  }
  text(dc, A.small, px, iy(145), inner, 18, COL_MUTED,
       A.doc.selected_count > 1 ? L"MULTIPLE OBJECTS" : L"NAME");
  text(dc, A.bold, px, iy(209), inner, 23, COL_TEXT, L"TRANSFORM");
  const wchar_t *xyz[] = {L"X", L"Y", L"Z"};
  for (int i = 0; i < 3; i++)
    text(dc, A.small, px + i * (col + 6), iy(232), col, 16,
         i == 0   ? RGB(220, 135, 130)
         : i == 1 ? RGB(133, 204, 160)
                  : RGB(135, 175, 232),
         xyz[i]);
  text(dc, A.small, px, iy(280), inner, 26, COL_MUTED, L"SIZE / metres");
  text(dc, A.bold, px, iy(355), inner, 23, COL_TEXT, L"SURFACE & TYPE");
  text(dc, A.small, px, iy(449), inner, 21, COL_MUTED, L"TINT / LIGHT COLOR   R   G   B");
  LevelEntity *entity = ed_entity(&A.doc, selected_id());
  const wchar_t *pa = L"PARAMETER", *pb = L"SECONDARY";
  if (entity)
    switch (entity->type) {
    case LE_SPAWN:
    case LE_CHECKPOINT:
      pa = L"YAW (degrees)";
      pb = L"-";
      break;
    case LE_LIGHT:
      pa = L"RADIUS (m)";
      pb = L"SHAFT END Y";
      break;
    case LE_PICKUP:
      pa = L"ITEM (1 / 2 / 3)";
      pb = L"-";
      break;
    case LE_WAYPOINT:
      pa = L"CHECKPOINT LEG";
      pb = L"-";
      break;
    case LE_GOAL:
      pa = L"1 FINISH / 2 TRAIN";
      pb = L"-";
      break;
    default:
      pa = pb = L"-";
      break;
    }
  else if (ed_brush(&A.doc, selected_id())) {
    pa = L"LIGHT GRID (1-4)";
    pb = L"FACE SKIP MASK";
  }
  text(dc, A.small, px, iy(518), inner / 2, 20, COL_MUTED, pa);
  text(dc, A.small, px + (inner + 8) / 2, iy(518), inner / 2, 20, COL_MUTED, pb);
  text(dc, A.small, px, iy(613), inner, 20, COL_MUTED,
       entity && entity->type == LE_WAYPOINT ? L"WAYPOINT HINT (UTF-8)" : L"OBJECT INFORMATION");
}
static void advanced_layout(void) {
  for (int i = 0; i < O_COUNT; i++)
    if (A.opts[i])
      ShowWindow(A.opts[i], SW_HIDE);
  for (int i = 0; i < 5; i++)
    if (A.uv[i])
      ShowWindow(A.uv[i], A.tool == TOOL_FACE ? SW_SHOW : SW_HIDE);
  for (int i = 0; i < P_COUNT; i++)
    if (A.prop[i])
      ShowWindow(A.prop[i],
                 A.tool != TOOL_FACE || i == P_NAME || i == P_MATERIAL || i == P_APPLY ? SW_SHOW : SW_HIDE);
  if (A.tool == TOOL_SCULPT && A.radius_brush) {
    MoveWindow(A.opts[O_RADIUS], 87, 142, 61, 26, TRUE);
    MoveWindow(A.opts[O_STRENGTH], 311, 142, 76, 26, TRUE);
    MoveWindow(A.opts[O_SCULPT_MODE], 458, 142, 180, 160, TRUE);
    ShowWindow(A.opts[O_RADIUS], SW_SHOW);
    ShowWindow(A.opts[O_STRENGTH], SW_SHOW);
    ShowWindow(A.opts[O_SCULPT_MODE], SW_SHOW);
  } else if (A.tool == TOOL_ROTATE) {
    MoveWindow(A.opts[O_AXIS], 65, 142, 104, 140, TRUE);
    MoveWindow(A.opts[O_ANGLE], 271, 142, 69, 26, TRUE);
    ShowWindow(A.opts[O_AXIS], SW_SHOW);
    ShowWindow(A.opts[O_ANGLE], SW_SHOW);
  } else if (A.tool == TOOL_CLIP) {
    MoveWindow(A.opts[O_CLIP_KEEP], 65, 142, 172, 140, TRUE);
    ShowWindow(A.opts[O_CLIP_KEEP], SW_SHOW);
  }
  if (A.tool == TOOL_FACE) {
    int px = A.width - A.right + 10, inner = A.right - 30;
    MoveWindow(A.prop[P_MATERIAL], px, iy(269), inner, 200, TRUE);
    for (int i = 0; i < 4; i++)
      MoveWindow(A.uv[i], px + (i % 2) * (inner + 8) / 2, iy(i < 2 ? 372 : 436), (inner - 8) / 2, 27, TRUE);
    MoveWindow(A.uv[4], px, iy(502), inner, 27, TRUE);
    MoveWindow(A.prop[P_APPLY], px, iy(701), inner, 34, TRUE);
  }
}
static bool face_valid(void) {
  return A.face_id && A.doc.selected_count == 1 && A.doc.selected[0] == A.face_id &&
         ed_selectable(&A.doc, A.face_id) && level_face_uv(&A.doc.level, A.face_id, A.face_index) != NULL;
}
static bool advanced_properties(void) {
  if (A.tool != TOOL_FACE) {
    SetWindowTextW(A.prop[P_APPLY], L"Apply properties");
    return false;
  }
  A.refreshing = true;
  bool valid = face_valid();
  LevelBrush *b = valid ? ed_brush(&A.doc, A.face_id) : NULL;
  wchar_t name[160];
  utf8_to_wide(b ? b->name : "Click an individual face", name, 160);
  SetWindowTextW(A.prop[P_NAME], name);
  EnableWindow(A.prop[P_NAME], FALSE);
  LevelUV uv = {.scale = {1, 1}, .enabled = 1};
  int material = -1;
  if (valid) {
    LevelUV *source = level_face_uv(&A.doc.level, A.face_id, A.face_index);
    if (source->enabled)
      uv = *source;
    const LevelConvex *p = level_convex_const(&A.doc.level, A.face_id);
    material = p ? p->face[A.face_index].material : b->tex[A.face_index];
  }
  int row = 0, count = (int)SendMessageW(A.prop[P_MATERIAL], CB_GETCOUNT, 0, 0);
  for (int i = 1; i < count; i++)
    if ((int)SendMessageW(A.prop[P_MATERIAL], CB_GETITEMDATA, (WPARAM)i, 0) == material)
      row = i;
  SendMessageW(A.prop[P_MATERIAL], CB_SETCURSEL, (WPARAM)row, 0);
  A.material_initial = row;
  EnableWindow(A.prop[P_MATERIAL], valid);
  float values[] = {uv.scale[0], uv.scale[1], uv.offset[0], uv.offset[1], uv.rotation};
  for (int i = 0; i < 5; i++) {
    window_value(A.uv[i], values[i]);
    EnableWindow(A.uv[i], valid);
  }
  SetWindowTextW(A.prop[P_APPLY], L"Apply face / UV");
  EnableWindow(A.prop[P_APPLY], valid);
  A.refreshing = false;
  return true;
}
static bool advanced_apply(void) {
  if (A.tool != TOOL_FACE)
    return false;
  if (!face_valid()) {
    set_message(L"Face Edit: click one face first.");
    return true;
  }
  LevelUV uv = {.enabled = 1};
  float values[5];
  for (int i = 0; i < 5; i++)
    if (!window_number(A.uv[i], &values[i])) {
      error_message("UV fields need finite decimal numbers.");
      return true;
    }
  uv.scale[0] = values[0];
  uv.scale[1] = values[1];
  uv.offset[0] = values[2];
  uv.offset[1] = values[3];
  uv.rotation = values[4];
  int row = (int)SendMessageW(A.prop[P_MATERIAL], CB_GETCURSEL, 0, 0);
  int material = row > 0 ? (int)SendMessageW(A.prop[P_MATERIAL], CB_GETITEMDATA, (WPARAM)row, 0) : -1;
  if (!ed_face_apply(&A.doc, A.face_id, A.face_index, material, &uv, 0)) {
    error_message("Invalid UV: non-zero scale magnitude 0.03125..1024, offsets +/-100000px, rotation "
                  "+/-36000 degrees.");
    return true;
  }
  changed(true);
  set_message(L"Only the selected face was changed. Material + UV are stored in PMAP3 and use the same "
              L"mapping on Xbox. One Undo step.");
  SetFocus(A.canvas);
  return true;
}
/* Reusable native numeric form for primitive/Bevel settings. */
static struct {
  HWND field[6];
  int count, combo;
  bool done, accepted;
  float values[6];
} Form;
static LRESULT CALLBACK form_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
    if (LOWORD(wp) == IDOK) {
      for (int i = 0; i < Form.count; i++) {
        if (i == Form.combo)
          Form.values[i] = (float)SendMessageW(Form.field[i], CB_GETCURSEL, 0, 0);
        else if (!window_number(Form.field[i], &Form.values[i])) {
          modal_message(h, L"Use finite decimal numbers, with a dot.", L"Invalid settings",
                        MB_OK | MB_ICONWARNING);
          return 0;
        }
      }
      Form.accepted = true;
    }
    DestroyWindow(h);
    return 0;
  }
  if (msg == WM_CLOSE) {
    DestroyWindow(h);
    return 0;
  }
  if (msg == WM_DESTROY) {
    Form.done = true;
    return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
static bool ask_values(const wchar_t *title, const wchar_t *const *labels, int count, float *values,
                       int combo, const wchar_t *help) {
  WNDCLASSW wc = {.lpfnWndProc = form_proc,
                  .hInstance = A.instance,
                  .lpszClassName = L"PanelkaToolSettings",
                  .hCursor = LoadCursorW(NULL, IDC_ARROW),
                  .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1)};
  RegisterClassW(&wc);
  RECT r;
  GetWindowRect(A.window, &r);
  Form.count = count;
  Form.combo = combo;
  Form.done = Form.accepted = false;
  int height = 170 + count * 40;
  HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, title, WS_CAPTION | WS_SYSMENU | WS_POPUP,
                           (r.left + r.right - 550) / 2, (r.top + r.bottom - height) / 2, 550, height,
                           A.window, NULL, A.instance, NULL);
  if (!h)
    return false;
  for (int i = 0; i < count; i++) {
    HWND label = CreateWindowW(L"STATIC", labels[i], WS_CHILD | WS_VISIBLE, 18, 20 + i * 40, 250, 24, h, NULL,
                               A.instance, NULL);
    SendMessageW(label, WM_SETFONT, (WPARAM)A.font, 0);
    Form.field[i] = CreateWindowExW(
        i == combo ? 0 : WS_EX_CLIENTEDGE, i == combo ? L"COMBOBOX" : L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | (i == combo ? CBS_DROPDOWNLIST : ES_AUTOHSCROLL), 282,
        17 + i * 40, 235, i == combo ? 140 : 28, h, (HMENU)(INT_PTR)(50 + i), A.instance, NULL);
    SendMessageW(Form.field[i], WM_SETFONT, (WPARAM)A.font, 0);
    if (i == combo) {
      const wchar_t *axis[] = {L"X / horizontal", L"Y / up", L"Z / horizontal"};
      for (int k = 0; k < 3; k++)
        SendMessageW(Form.field[i], CB_ADDSTRING, 0, (LPARAM)axis[k]);
      SendMessageW(Form.field[i], CB_SETCURSEL, (WPARAM)(int)values[i], 0);
    } else {
      window_value(Form.field[i], values[i]);
      SetWindowSubclass(Form.field[i], edit_shortcuts, 1, 0);
    }
  }
  HWND label = CreateWindowW(L"STATIC", help, WS_CHILD | WS_VISIBLE, 18, 24 + count * 40, 505, 48, h, NULL,
                             A.instance, NULL);
  SendMessageW(label, WM_SETFONT, (WPARAM)A.font, 0);
  HWND ok = CreateWindowW(L"BUTTON", L"Create / Apply", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                          276, height - 80, 125, 30, h, (HMENU)IDOK, A.instance, NULL);
  SendMessageW(ok, WM_SETFONT, (WPARAM)A.font, 0);
  HWND cancel = CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 413, height - 80, 104,
                              30, h, (HMENU)IDCANCEL, A.instance, NULL);
  SendMessageW(cancel, WM_SETFONT, (WPARAM)A.font, 0);
  EnableWindow(A.window, FALSE);
  ShowWindow(h, SW_SHOW);
  SetFocus(Form.field[0]);
  MSG m;
  while (!Form.done && GetMessageW(&m, NULL, 0, 0) > 0) {
    if (!IsDialogMessageW(h, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  EnableWindow(A.window, TRUE);
  SetForegroundWindow(A.window);
  SetFocus(A.canvas);
  wake_viewport();
  if (Form.accepted)
    memcpy(values, Form.values, (size_t)count * sizeof *values);
  return Form.accepted;
}
static void assign_material(int material) {
  if (A.tool == TOOL_FACE && face_valid()) {
    LevelBrush *b = ed_brush(&A.doc, A.face_id);
    LevelConvex *p = level_convex(&A.doc.level, A.face_id);
    if (p)
      p->face[A.face_index].material = (uint16_t)material;
    else
      b->tex[A.face_index] = (uint16_t)material;
    return;
  }
  for (int i = 0; i < A.doc.selected_count; i++) {
    LevelBrush *b = ed_brush(&A.doc, A.doc.selected[i]);
    if (!b)
      continue;
    for (int f = 0; f < 6; f++)
      b->tex[f] = (uint16_t)material;
    LevelConvex *p = level_convex(&A.doc.level, b->id);
    if (p)
      for (int f = 0; f < p->face_count; f++)
        p->face[f].material = (uint16_t)material;
  }
}
static void browse_assets(void) {
  EdAssetChoice *choice = calloc(1, sizeof *choice);
  if (!choice) {
    error_message("Out of memory opening Asset Browser");
    return;
  }
  bool chosen = ew_browse_assets(A.window, A.instance, A.font, &A.doc.level, materials, material_names,
                                 (int)(sizeof materials / sizeof materials[0]), atlas_px, choice);
  wake_viewport();
  if (!chosen) {
    free(choice);
    SetFocus(A.canvas);
    return;
  }
  int material = choice->material;
  char path[LEVEL_ASSET_PATH], name[LEVEL_NAME_SIZE], message[512];
  if (material < 0) {
    if (A.doc.level.texture_count == LEVEL_MAX_TEXTURES) {
      free(choice);
      error_message("This map already has 32 custom textures. Reuse a map material.");
      return;
    }
    if (!A.path[0] && !save_document(false)) {
      free(choice);
      return;
    }
    if (!ew_import_path(A.window, A.path, choice->source, false, path, name, message, sizeof message)) {
      free(choice);
      error_message(message);
      return;
    }
  }
  free(choice);
  if (!ed_begin(&A.doc)) {
    error_message("Not enough memory for material Undo");
    return;
  }
  if (material < 0) {
    int slot = 0;
    while (slot < LEVEL_MAX_TEXTURES && level_texture(&A.doc.level, LEVEL_TEXTURE_FIRST + slot))
      slot++;
    material = LEVEL_TEXTURE_FIRST + slot;
    LevelTexture *t = &A.doc.level.textures[A.doc.level.texture_count++];
    memset(t, 0, sizeof *t);
    t->material = (uint16_t)material;
    strcpy(t->path, path);
    strcpy(t->name, name);
  }
  assign_material(material);
  A.paint_material = material;
  ed_commit(&A.doc);
  changed(true);
  SetFocus(A.canvas);
  set_message(A.tool == TOOL_FACE && face_valid()
                  ? L"Asset Browser: material applied to the selected FACE only. UV mapping was preserved."
                  : L"Asset Browser: material selected for new blocks and applied to selected brushes. "
                    L"Source images remain unchanged; Save/F6 carries imported PTX assets.");
}
static bool read_active_options(void) {
  float a, b;
  if (A.tool == TOOL_ROTATE) {
    if (!window_number(A.opts[O_ANGLE], &a) || fabsf(a) < 0.1f || fabsf(a) > 360) {
      error_message("Angle / snap step: finite, non-zero -360..360 degrees, magnitude at least 0.1.");
      return false;
    }
    A.rotate_step = a;
  }
  if (A.tool == TOOL_SCULPT && A.radius_brush) {
    if (!window_number(A.opts[O_RADIUS], &a) || !window_number(A.opts[O_STRENGTH], &b) || a < 0.125f ||
        a > 64 || b <= 0 || b > 16) {
      error_message("Radius must be 0.125..64 metres; strength must be greater than 0 and at most 16.");
      return false;
    }
    A.brush_radius = a;
    A.brush_strength = b;
  }
  return true;
}
static bool advanced_command(int id) {
  bool geometry = false;
  switch (id) {
  case C_GEOMETRY_TAB:
    A.category = 0;
    if (A.tool == TOOL_SCULPT || A.tool == TOOL_FACE)
      A.tool = TOOL_MOVE;
    break;
  case C_SCULPT_TAB:
  case C_SCULPT_RADIUS:
  case C_SCULPT_POINT:
    A.category = 1;
    A.tool = TOOL_SCULPT;
    if (id != C_SCULPT_TAB)
      A.radius_brush = id == C_SCULPT_RADIUS;
    break;
  case C_MATERIAL_TAB:
  case C_FACE:
    A.category = 2;
    A.tool = TOOL_FACE;
    break;
  case C_ROTATE:
    A.category = 0;
    A.tool = TOOL_ROTATE;
    break;
  case C_VERTEX:
    A.category = 0;
    A.tool = TOOL_VERTEX;
    break;
  case C_CLIP:
    A.category = 0;
    A.tool = TOOL_CLIP;
    break;
  case C_GRID_DOWN:
    A.doc.grid = fmaxf(0.0625f, A.doc.grid * 0.5f);
    break;
  case C_GRID_UP:
    A.doc.grid = fminf(16, A.doc.grid * 2);
    break;
  case C_RADIUS_DOWN:
  case C_RADIUS_UP:
    A.brush_radius = clampf(A.brush_radius * (id == C_RADIUS_UP ? 1.25f : 0.8f), 0.125f, 64);
    window_value(A.opts[O_RADIUS], A.brush_radius);
    break;
  case C_ASSETS:
    browse_assets();
    return true;
  case C_ROTATE_APPLY:
    if (!read_active_options())
      return true;
    if (!A.doc.selected_count || !ed_begin(&A.doc)) {
      set_message(L"Select world brushes or entities to rotate.");
      return true;
    }
    if (!ed_rotate_drag(&A.doc, A.rotate_axis, A.rotate_step)) {
      ed_cancel(&A.doc);
      error_message("Rotate needs solid world boxes/ramps/convex brushes or entities, within world/convex "
                    "limits. Heightfield and moving-board/train rotations are not supported.");
      return true;
    }
    ed_commit(&A.doc);
    geometry = true;
    set_message(L"Rotation applied to real vertices and collision. One Undo. Maps require the 0.5+ XEX.");
    break;
  case C_CLIP_APPLY:
    if (!A.clip_ready) {
      set_message(L"Clip: draw a line in a Top / Front / Side view first.");
      return true;
    }
    if (!ed_clip_selection(&A.doc, A.clip_normal, A.clip_distance, A.clip_keep)) {
      error_message("Clip rejected. The plane must cross the interior of EVERY selected world brush and fit "
                    "geometry/brush budgets. No map changes were applied.");
      return true;
    }
    A.clip_ready = false;
    geometry = true;
    set_message(
        L"Clip: closed convex result(s), real render and collision geometry. The whole cut is one Undo.");
    break;
  case C_CYLINDER: {
    static const wchar_t *const labels[] = {L"Width X (m)", L"Height Y (m)", L"Depth Z (m)",
                                            L"Number of sides (3..32)", L"Cylinder axis"};
    float v[] = {4, 3, 4, 12, 1};
    if (!ask_values(L"Cylinder", labels, 5, v, 4,
                    L"Baked convex solid. Dimensions are world X/Y/Z; the axis selects the two end caps. W/E "
                    L"resize it afterwards."))
      return true;
    float center[3], lo[3], hi[3];
    creation_center(center);
    for (int k = 0; k < 3; k++) {
      lo[k] = center[k] - (k == 1 ? 0 : v[k] * 0.5f);
      hi[k] = lo[k] + v[k];
    }
    if (v[3] < 3 || v[3] > 32 || v[3] != roundf(v[3]) ||
        !ed_make_cylinder(&A.doc, lo, hi, (int)v[4], (int)v[3], A.paint_material)) {
      error_message("Cylinder rejected: positive bounded dimensions, integer sides 3..32, available "
                    "convex/brush budget required.");
      return true;
    }
    A.tool = TOOL_MOVE;
    A.category = 0;
    geometry = true;
    set_message(L"Cylinder created. Its sides and collision are real convex geometry; W/E/R move, resize and "
                L"rotate it.");
    break;
  }
  case C_BEVEL: {
    static const wchar_t *const labels[] = {L"Radius in metres (>=0.025)", L"Segments (integer 1..4)"};
    float v[] = {0.25f, 3};
    if (!ask_values(L"Bevel / rounded box edges", labels, 2, v, -1,
                    L"ALL edges of selected BOX world brushes. 1 = chamfer, 2..4 = rounded profile. Result "
                    L"is baked convex geometry; one Undo restores the box."))
      return true;
    if (v[1] < 1 || v[1] > 4 || v[1] != roundf(v[1]) || !ed_bevel(&A.doc, v[0], (int)v[1])) {
      error_message("Bevel needs BOX world brushes, a radius smaller than every half-dimension, 1..4 "
                    "segments and free convex budget. No changes were applied.");
      return true;
    }
    geometry = true;
    set_message(L"All box edges bevelled as a closed convex solid, including real Xbox collision. One Undo "
                L"restores the original boxes.");
    break;
  }
  case C_FACE_FIT:
  case C_FACE_WORLD:
    if (!face_valid() ||
        !ed_face_apply(&A.doc, A.face_id, A.face_index, -1, NULL, id == C_FACE_FIT ? 1 : 2)) {
      set_message(L"Face Edit: select a face first. Very small faces may need manual scale instead of Fit.");
      return true;
    }
    geometry = true;
    set_message(id == C_FACE_FIT
                    ? L"Fit: this face now spans one texture tile. Material and other faces were preserved."
                    : L"Aligned selected face to world-planar metre mapping. One tile = 3m at scale 1.");
    break;
  case C_GROUP_GEOMETRY:
  case C_GROUP_LIGHTS:
  case C_GROUP_GAMEPLAY:
  case C_GROUP_HELPERS: {
    A.doc.visible_groups ^= 1u << (id - C_GROUP_GEOMETRY);
    int kept = 0;
    for (int i = 0; i < A.doc.selected_count; i++)
      if (ed_selectable(&A.doc, A.doc.selected[i]))
        A.doc.selected[kept++] = A.doc.selected[i];
    A.doc.selected_count = kept;
    geometry = true;
    set_message(L"VisGroups changed editor visibility/picking only. Game rendering, lights, triggers and "
                L"collision are unchanged.");
    break;
  }
  case C_EDITOR_SHOW_ALL:
    if (ed_begin(&A.doc)) {
      for (int i = 0; i < A.doc.level.brush_count; i++)
        A.doc.level.brushes[i].editor_flags = 0;
      for (int i = 0; i < A.doc.level.entity_count; i++)
        A.doc.level.entities[i].editor_flags = 0;
      ed_commit(&A.doc);
    }
    A.doc.visible_groups = 15;
    geometry = true;
    break;
  default:
    return false;
  }
  layout();
  changed(geometry);
  SetFocus(A.canvas);
  return true;
}
static bool read_poly(uint32_t id, LevelConvex *out) {
  const LevelBrush *b = ed_brush(&A.doc, id);
  if (!b || b->kind != LB_SOLID || b->shape == LS_DISPLACEMENT)
    return false;
  const LevelConvex *p = level_convex_const(&A.doc.level, id);
  if (p) {
    *out = *p;
    return true;
  }
  return poly_from_brush(b, out);
}
static float segment_hit(float x, float y, float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
  if (len < 1)
    return 1e20f;
  float t = ((x - ax) * dx + (y - ay) * dy) / len;
  if (t < 0.08f || t > 0.92f)
    return 1e20f;
  return hypotf(x - ax - t * dx, y - ay - t * dy);
}
static bool sculpt_location(const EdView *v, int x, int y, float position[3]) {
  float origin[3], dir[3], best = 1e30f;
  ev_ray(v, (float)x, (float)y, origin, dir);
  bool found = false;
  for (int i = 0; i < A.doc.selected_count; i++) {
    const LevelBrush *b = ed_brush(&A.doc, A.doc.selected[i]);
    if (!b || b->shape != LS_DISPLACEMENT)
      continue;
    const LevelDisplacement *grid = level_displacement_const(&A.doc.level, b->id);
    float at;
    int face;
    if (geo_pick(b, grid, NULL, origin, dir, &at, &face) && face == 2 && at < best) {
      best = at;
      for (int k = 0; k < 3; k++)
        position[k] = origin[k] + dir[k] * at;
      found = true;
    }
  }
  if (found)
    return true;
  /* Front/side views can acquire a visible heightfield vertex, while Top and
   * Perspective normally use an exact top-surface ray hit. */
  best = 18;
  for (int i = 0; i < A.doc.selected_count; i++) {
    const LevelBrush *b = ed_brush(&A.doc, A.doc.selected[i]);
    if (!b || b->shape != LS_DISPLACEMENT)
      continue;
    const LevelDisplacement *g = level_displacement_const(&A.doc.level, b->id);
    if (!g)
      continue;
    int m = 1 << g->power;
    for (int z = 0; z <= m; z++)
      for (int xx = 0; xx <= m; xx++) {
        float p[3] = {b->min[0] + (b->max[0] - b->min[0]) * (float)xx / m, 0,
                      b->min[2] + (b->max[2] - b->min[2]) * (float)z / m},
              sx, sy;
        p[1] = geo_top(b->min, b->max, b->shape, g, p[0], p[2], NULL);
        if (ev_project(v, p, &sx, &sy, NULL) && hypotf(sx - x, sy - y) < best) {
          best = hypotf(sx - x, sy - y);
          memcpy(position, p, sizeof p);
          found = true;
        }
      }
  }
  return found;
}
static bool advanced_down(const EdView *v, int index, int x, int y) {
  if (!read_active_options())
    return true;
  if (A.tool == TOOL_FACE) {
    uint32_t id = pick_at(v, x, y);
    LevelBrush *b = ed_brush(&A.doc, id);
    float o[3], d[3], distance;
    int face;
    ev_ray(v, (float)x, (float)y, o, d);
    if (b && geo_pick(b, level_displacement_const(&A.doc.level, id), level_convex_const(&A.doc.level, id), o,
                      d, &distance, &face)) {
      A.face_id = id;
      A.face_index = face;
      ed_select(&A.doc, id, false);
      changed(false);
      set_message(L"Face selected. Material and UV settings at right affect ONLY this face. Asset Browser "
                  L"can apply an existing or imported texture.");
    } else
      set_message(L"Face Edit: click an editable brush surface, not an entity or legacy detail.");
    return true;
  }
  if (A.tool == TOOL_CLIP) {
    if (!index) {
      set_message(L"Clip: draw the cut in Top, Front or Side so the plane is unambiguous.");
      return true;
    }
    if (!A.doc.selected_count) {
      uint32_t id = pick_at(v, x, y);
      if (ed_brush(&A.doc, id))
        select_id(id, false);
      else {
        set_message(L"Select a world brush, then draw a clipping line.");
        return true;
      }
    }
    float r[3], u[3], f[3], lo[3], hi[3];
    ev_basis(v, r, u, f);
    ed_bounds(&A.doc, true, lo, hi);
    for (int k = 0; k < 3; k++)
      A.drag.center[k] = (lo[k] + hi[k]) * 0.5f;
    memcpy(A.drag.normal, f, sizeof f);
    if (!ev_plane(v, (float)x, (float)y, A.drag.center, f, A.clip_a))
      return true;
    for (int k = 0; k < 3; k++)
      A.clip_a[k] = ed_snap(&A.doc, A.clip_a[k]);
    memcpy(A.clip_b, A.clip_a, sizeof A.clip_a);
    A.clip_ready = false;
    A.drag.mode = DRAG_CLIP;
    SetCapture(A.canvas);
    return true;
  }
  if (A.tool == TOOL_ROTATE) {
    uint32_t id = pick_at(v, x, y);
    if (id && !ed_selected(&A.doc, id))
      select_id(id, false);
    if (!A.doc.selected_count) {
      set_message(L"Rotate: select world geometry or entities first.");
      return true;
    }
    if (!ed_begin(&A.doc))
      return true;
    A.drag.mode = DRAG_ROTATE;
    A.drag.axis = A.rotate_axis;
    SetCapture(A.canvas);
    return true;
  }
  if (A.tool == TOOL_VERTEX) {
    uint32_t id = selected_id();
    LevelConvex p;
    if (!id || !read_poly(id, &p)) {
      id = pick_at(v, x, y);
      if (ed_brush(&A.doc, id)) {
        select_id(id, false);
        A.vertex_id = 0;
      } else
        set_message(L"Vertex Edit: select one solid world box, ramp or convex brush (not a heightfield).");
      return true;
    }
    if (A.vertex_id != id) {
      A.vertex_id = id;
      memset(A.vertex_selected, 0, sizeof A.vertex_selected);
    }
    bool hit[POLY_MAX_VERTS] = {0};
    int nearest = -1;
    float best = 10, depth = 1e30f;
    for (int i = 0; i < p.vertex_count; i++) {
      float sx, sy, z;
      if (!ev_project(v, p.vertex[i], &sx, &sy, &z))
        continue;
      float distance = hypotf(sx - x, sy - y);
      if (distance < best - 0.5f || (fabsf(distance - best) < 0.5f && z < depth)) {
        best = distance;
        nearest = i;
        depth = z;
      }
    }
    if (nearest >= 0) {
      hit[nearest] = true;
      if (index)
        for (int i = 0; i < p.vertex_count; i++) {
          float sx, sy, ax, ay;
          if (ev_project(v, p.vertex[i], &sx, &sy, NULL) &&
              ev_project(v, p.vertex[nearest], &ax, &ay, NULL) && hypotf(sx - ax, sy - ay) < 1.5f)
            hit[i] = true;
        }
    } else {
      int aa = -1, bb = -1;
      best = 9;
      for (int f = 0; f < p.face_count; f++)
        for (int j = 0; j < p.face[f].count; j++) {
          int a = p.face[f].index[j], b = p.face[f].index[(j + 1) % p.face[f].count];
          float ax, ay, bx, by;
          if (!ev_project(v, p.vertex[a], &ax, &ay, NULL) || !ev_project(v, p.vertex[b], &bx, &by, NULL))
            continue;
          float d = segment_hit((float)x, (float)y, ax, ay, bx, by);
          if (d < best) {
            best = d;
            aa = a;
            bb = b;
          }
        }
      if (aa >= 0)
        hit[aa] = hit[bb] = true;
    }
    bool any = false, already = false;
    for (int i = 0; i < p.vertex_count; i++)
      if (hit[i]) {
        any = true;
        if (A.vertex_selected[i])
          already = true;
      }
    if (!any) {
      uint32_t other = pick_at(v, x, y);
      if (other && other != id) {
        select_id(other, false);
        A.vertex_id = 0;
      }
      return true;
    }
    if (ctrl()) {
      for (int i = 0; i < p.vertex_count; i++)
        if (hit[i])
          A.vertex_selected[i] = !A.vertex_selected[i];
      A.dirty_gl = true;
      return true;
    }
    if (!already) {
      memset(A.vertex_selected, 0, sizeof A.vertex_selected);
      memcpy(A.vertex_selected, hit, sizeof hit);
    }
    int count = 0;
    memset(A.drag.center, 0, sizeof A.drag.center);
    for (int i = 0; i < p.vertex_count; i++)
      if (A.vertex_selected[i]) {
        count++;
        for (int k = 0; k < 3; k++)
          A.drag.center[k] += p.vertex[i][k];
      }
    for (int k = 0; k < 3; k++)
      A.drag.center[k] /= count;
    float r[3], u[3];
    ev_basis(v, r, u, A.drag.normal);
    if (!ev_plane(v, (float)x, (float)y, A.drag.center, A.drag.normal, A.drag.point))
      return true;
    if (ed_begin(&A.doc)) {
      A.drag.brush_id = id;
      A.drag.mode = DRAG_VERTEX;
      SetCapture(A.canvas);
    }
    return true;
  }
  if (A.tool == TOOL_SCULPT && A.radius_brush) {
    uint32_t id = pick_at(v, x, y);
    LevelBrush *b = ed_brush(&A.doc, id);
    if (b && b->shape == LS_DISPLACEMENT && !ed_selected(&A.doc, id))
      select_id(id, false);
    if (!sculpt_location(v, x, y, A.sculpt_position)) {
      set_message(L"Radius Brush: hover over a displacement top, or Create Grid from selected box/ramp. Use "
                  L"Point Edit for precise individual vertices.");
      return true;
    }
    A.sculpt_hit = true;
    memcpy(A.drag.point, A.sculpt_position, sizeof A.drag.point);
    float sx, sy, ex, ey, up[3] = {A.sculpt_position[0], A.sculpt_position[1] + 1, A.sculpt_position[2]};
    A.drag.sculpt_scale = v->half_height * 2 / fmaxf(1, (float)v->height);
    if (ev_project(v, A.sculpt_position, &sx, &sy, NULL) && ev_project(v, up, &ex, &ey, NULL) &&
        hypotf(ex - sx, ey - sy) > 2)
      A.drag.sculpt_scale = 1 / hypotf(ex - sx, ey - sy);
    if (ed_begin(&A.doc)) {
      A.drag.mode = DRAG_BRUSH;
      SetCapture(A.canvas);
    }
    return true;
  }
  return false;
}
static bool advanced_move(int x, int y) {
  int mode = A.drag.mode;
  if (mode == DRAG_CLIP) {
    const EdView *v = &A.views[A.drag.view];
    if (!ev_plane(v, (float)x, (float)y, A.drag.center, A.drag.normal, A.clip_b))
      return true;
    for (int k = 0; k < 3; k++)
      A.clip_b[k] = ed_snap(&A.doc, A.clip_b[k]);
    float delta[3];
    for (int k = 0; k < 3; k++)
      delta[k] = A.clip_b[k] - A.clip_a[k];
    cross3(delta, A.drag.normal, A.clip_normal);
    float length = sqrtf(dot3(A.clip_normal, A.clip_normal));
    A.clip_ready = length > 0.025f;
    if (A.clip_ready) {
      for (int k = 0; k < 3; k++)
        A.clip_normal[k] /= length;
      A.clip_distance = dot3(A.clip_normal, A.clip_a);
    }
    A.dirty_gl = true;
    InvalidateRect(A.window, NULL, FALSE);
    return true;
  }
  if (mode == DRAG_ROTATE) {
    float angle = ((float)x - A.drag.start_x) * 0.5f;
    if (!shift())
      angle = roundf(angle / fabsf(A.rotate_step)) * fabsf(A.rotate_step);
    A.drag.invalid = !ed_rotate_drag(&A.doc, A.drag.axis, angle);
    A.dirty_geometry = A.dirty_gl = true;
    wchar_t message[200];
    swprintf(message, 200, L"Rotate %c: %.2f degrees%ls. Release commits one Undo; Esc cancels.",
             "XYZ"[A.drag.axis], (double)angle, A.drag.invalid ? L" / REJECTED" : L"");
    set_message(message);
    return true;
  }
  if (mode == DRAG_VERTEX) {
    float p[3], delta[3];
    if (!ev_plane(&A.views[A.drag.view], (float)x, (float)y, A.drag.center, A.drag.normal, p))
      return true;
    for (int k = 0; k < 3; k++)
      delta[k] = ed_snap(&A.doc, p[k] - A.drag.point[k]);
    A.drag.invalid = !ed_vertex_drag(&A.doc, A.drag.brush_id, A.vertex_selected, delta);
    A.dirty_geometry = A.dirty_gl = true;
    set_message(
        A.drag.invalid
            ? L"REJECTED deformation: would make an interior/degenerate vertex, invalid solid or exceed "
              L"limits. Release cancels this drag."
            : L"Vertex/edge move preview: valid closed convex solid. Release commits one Undo; Esc cancels.");
    return true;
  }
  if (mode == DRAG_BRUSH) {
    float amount = ((float)A.drag.start_y - y) * A.drag.sculpt_scale * A.brush_strength;
    if (A.sculpt_mode == 0)
      amount = ed_snap(&A.doc, amount);
    else
      amount =
          fminf(1, (0.25f + fabsf(((float)A.drag.start_y - y) * A.drag.sculpt_scale)) * A.brush_strength);
    ed_sculpt_area(&A.doc, A.drag.point[0], A.drag.point[2], A.brush_radius, amount, A.sculpt_mode,
                   A.drag.point[1], true);
    A.dirty_geometry = A.dirty_gl = true;
    return true;
  }
  if (!mode && A.tool == TOOL_SCULPT && A.radius_brush) {
    int index = view_at(x, y);
    A.sculpt_hit =
        index >= 0 && y >= A.views[index].y && sculpt_location(&A.views[index], x, y, A.sculpt_position);
    A.dirty_gl = true;
    return true;
  }
  return false;
}
static bool advanced_up(int x, int y) {
  int mode = A.drag.mode;
  if (mode != DRAG_CLIP && mode != DRAG_ROTATE && mode != DRAG_VERTEX && mode != DRAG_BRUSH)
    return false;
  advanced_move(x, y);
  if (mode == DRAG_CLIP) {
    A.drag.mode = DRAG_NONE;
    ReleaseCapture();
    A.dirty_gl = true;
    set_message(A.clip_ready ? L"Clip plane ready. Choose Both / Front / Back, then Enter or Apply Clip. Esc "
                               L"discards the plane; no geometry has changed yet."
                             : L"Clip cancelled: draw a non-zero line in an orthographic view.");
    return true;
  }
  bool invalid = A.drag.invalid;
  end_drag(invalid);
  if (invalid)
    set_message(L"Invalid transform rejected: this drag was cancelled, with no partial edit or Undo entry.");
  else if (mode == DRAG_BRUSH)
    set_message(L"Radius brush stroke committed as one Undo. Point Edit and V Subdivide remain available. "
                L"Radius is measured in metres.");
  return true;
}
static float sculpt_y(float x, float z, float fallback) {
  for (int i = 0; i < A.doc.selected_count; i++) {
    const LevelBrush *b = ed_brush(&A.doc, A.doc.selected[i]);
    if (!b || b->shape != LS_DISPLACEMENT || x < b->min[0] || x > b->max[0] || z < b->min[2] || z > b->max[2])
      continue;
    return geo_top(b->min, b->max, b->shape, level_displacement_const(&A.doc.level, b->id), x, z, NULL);
  }
  return fallback;
}
static bool face_overlay(const GeoQuad *q, void *ctx) {
  int face = *(const int *)ctx;
  if (q->face != face)
    return true;
  glColor4f(1, 0.65f, 0.15f, 0.22f);
  glBegin(GL_QUADS);
  for (int j = 0; j < 4; j++)
    glVertex3fv(q->p[j]);
  glEnd();
  glColor4f(1, 0.78f, 0.24f, 1);
  glBegin(GL_LINE_LOOP);
  for (int j = 0; j < 4; j++)
    glVertex3fv(q->p[j]);
  glEnd();
  return true;
}
static void advanced_draw(const EdView *v) {
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_DEPTH_TEST);
  if (A.tool == TOOL_FACE && face_valid()) {
    const LevelBrush *b = ed_brush(&A.doc, A.face_id);
    LevelBrush visible = *b;
    visible.skip = 0;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(2);
    geo_visit_full(&visible, level_displacement_const(&A.doc.level, b->id),
                   level_convex_const(&A.doc.level, b->id), face_overlay, &A.face_index);
    glDisable(GL_BLEND);
    glLineWidth(1);
  }
  if (A.tool == TOOL_VERTEX && A.doc.selected_count == 1) {
    LevelConvex p;
    uint32_t id = selected_id();
    if (read_poly(id, &p)) {
      if (A.vertex_id != id) {
        A.vertex_id = id;
        memset(A.vertex_selected, 0, sizeof A.vertex_selected);
      }
      glPointSize(9);
      glBegin(GL_POINTS);
      for (int i = 0; i < p.vertex_count; i++) {
        if (A.vertex_selected[i])
          glColor3f(1, A.drag.invalid ? 0.2f : 0.7f, 0.15f);
        else
          glColor3f(0.45f, 0.85f, 1);
        glVertex3fv(p.vertex[i]);
      }
      glEnd();
      glPointSize(5);
      glColor3f(0.4f, 0.6f, 0.68f);
      glBegin(GL_POINTS);
      for (int f = 0; f < p.face_count; f++)
        for (int j = 0; j < p.face[f].count; j++) {
          const float *a = p.vertex[p.face[f].index[j]],
                      *b = p.vertex[p.face[f].index[(j + 1) % p.face[f].count]];
          glVertex3f((a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f, (a[2] + b[2]) * 0.5f);
        }
      glEnd();
      glPointSize(1);
    }
  }
  if (A.tool == TOOL_ROTATE && A.doc.selected_count) {
    float lo[3], hi[3], c[3];
    ed_bounds(&A.doc, true, lo, hi);
    for (int k = 0; k < 3; k++)
      c[k] = (lo[k] + hi[k]) * 0.5f;
    float radius = gizmo_length(v, c) * 1.25f;
    int u = (A.rotate_axis + 1) % 3, w = (A.rotate_axis + 2) % 3;
    glLineWidth(2);
    glColor3f(1, 0.73f, 0.3f);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 64; i++) {
      float p[3] = {c[0], c[1], c[2]}, a = (float)i * 6.2831853f / 64;
      p[u] += cosf(a) * radius;
      p[w] += sinf(a) * radius;
      glVertex3fv(p);
    }
    glEnd();
    glLineWidth(1);
  }
  if (A.tool == TOOL_SCULPT && A.radius_brush && A.sculpt_hit) {
    glColor3f(0.45f, 1, 0.72f);
    glLineWidth(2);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 96; i++) {
      float angle = (float)i * 6.2831853f / 96, x = A.sculpt_position[0] + cosf(angle) * A.brush_radius,
            z = A.sculpt_position[2] + sinf(angle) * A.brush_radius;
      glVertex3f(x, sculpt_y(x, z, A.sculpt_position[1]) + 0.035f, z);
    }
    glEnd();
    glLineWidth(1);
    glPointSize(6);
    glBegin(GL_POINTS);
    glVertex3f(A.sculpt_position[0],
               sculpt_y(A.sculpt_position[0], A.sculpt_position[2], A.sculpt_position[1]) + 0.04f,
               A.sculpt_position[2]);
    glEnd();
    glPointSize(1);
  }
  if (A.tool == TOOL_CLIP && A.clip_ready) {
    glColor3f(0.35f, 1, 0.65f);
    glLineWidth(3);
    glBegin(GL_LINES);
    glVertex3fv(A.clip_a);
    glVertex3fv(A.clip_b);
    float c[3];
    for (int k = 0; k < 3; k++)
      c[k] = (A.clip_a[k] + A.clip_b[k]) * 0.5f;
    glVertex3fv(c);
    glVertex3f(c[0] + A.clip_normal[0], c[1] + A.clip_normal[1], c[2] + A.clip_normal[2]);
    glEnd();
    glLineWidth(1);
  }
  if (A.cutaway) {
    float x = v->type == ED_PERSPECTIVE ? v->eye[0] : v->center[0],
          z = v->type == ED_PERSPECTIVE ? v->eye[2] : v->center[2], y = A.work_y + 3.2f, size = 12;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1, 0.58f, 0.15f, 0.08f);
    glBegin(GL_QUADS);
    glVertex3f(x - size, y, z - size);
    glVertex3f(x + size, y, z - size);
    glVertex3f(x + size, y, z + size);
    glVertex3f(x - size, y, z + size);
    glEnd();
    glDisable(GL_BLEND);
    glColor3f(0.85f, 0.54f, 0.25f);
    glBegin(GL_LINE_LOOP);
    glVertex3f(x - size, y, z - size);
    glVertex3f(x + size, y, z - size);
    glVertex3f(x + size, y, z + size);
    glVertex3f(x - size, y, z + size);
    glEnd();
  }
}
static bool advanced_notification(int id, int notice) {
  if (id >= 2100 && id < 2100 + O_COUNT) {
    int field = id - 2100;
    if (notice == EN_CHANGE) {
      float value;
      if (window_number(A.opts[field], &value)) {
        if (field == O_RADIUS && value >= 0.125f && value <= 64)
          A.brush_radius = value;
        if (field == O_STRENGTH && value > 0 && value <= 16)
          A.brush_strength = value;
        if (field == O_ANGLE && fabsf(value) >= 0.1f && fabsf(value) <= 360)
          A.rotate_step = value;
      }
    } else if (notice == CBN_SELCHANGE) {
      int row = (int)SendMessageW(A.opts[field], CB_GETCURSEL, 0, 0);
      if (field == O_AXIS)
        A.rotate_axis = row;
      if (field == O_SCULPT_MODE)
        A.sculpt_mode = row;
      if (field == O_CLIP_KEEP)
        A.clip_keep = row == 0 ? 2 : row == 1 ? 1 : 0;
    }
    A.dirty_gl = true;
    return true;
  }
  return id >= 2200 && id < 2205;
}
static void advanced_enter(HWND field) {
  int id = GetDlgCtrlID(field);
  if (id >= 2200 && id < 2205)
    advanced_apply();
  else if (id == 2100 + O_ANGLE)
    command(C_ROTATE_APPLY);
  else
    SetFocus(A.canvas);
}
static LRESULT CALLBACK scene_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
  (void)id;
  (void)data;
  if (msg == WM_LBUTTONDOWN && GET_X_LPARAM(lp) < 48) {
    LRESULT result = SendMessageW(h, LB_ITEMFROMPOINT, 0, lp);
    if (!HIWORD(result)) {
      uint32_t object = (uint32_t)SendMessageW(h, LB_GETITEMDATA, LOWORD(result), 0);
      if (object && ed_flag_object(&A.doc, object, GET_X_LPARAM(lp) < 27 ? EDITOR_HIDDEN : EDITOR_LOCKED)) {
        changed(true);
        set_message(L"Scene eye/lock changed editor state only. Runtime visibility, lights and collision are "
                    L"unchanged. Undo restores this flag.");
      }
    }
    return 0;
  }
  return DefSubclassProc(h, msg, wp, lp);
}
static void advanced_controls(void) {
  A.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                              CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, A.window, NULL,
                              A.instance, NULL);
  SendMessageW(A.tooltip, TTM_SETMAXTIPWIDTH, 0, 430);
  for (int i = 0; i < O_COUNT; i++) {
    bool combo = i == O_SCULPT_MODE || i == O_AXIS || i == O_CLIP_KEEP;
    A.opts[i] = CreateWindowExW(combo ? 0 : WS_EX_CLIENTEDGE, combo ? L"COMBOBOX" : L"EDIT", L"",
                                WS_CHILD | WS_TABSTOP | (combo ? CBS_DROPDOWNLIST : ES_AUTOHSCROLL), 0, 0, 10,
                                10, A.window, (HMENU)(INT_PTR)(2100 + i), A.instance, NULL);
    SendMessageW(A.opts[i], WM_SETFONT, (WPARAM)A.font, 0);
    if (!combo)
      SetWindowSubclass(A.opts[i], edit_shortcuts, 1, 0);
  }
  const wchar_t *modes[] = {L"Raise / lower", L"Smooth patch", L"Flatten to hit Y"},
                *axis[] = {L"X axis", L"Y axis", L"Z axis"},
                *keep[] = {L"Both parts", L"Front (+ normal)", L"Back (- normal)"};
  for (int i = 0; i < 3; i++) {
    SendMessageW(A.opts[O_SCULPT_MODE], CB_ADDSTRING, 0, (LPARAM)modes[i]);
    SendMessageW(A.opts[O_AXIS], CB_ADDSTRING, 0, (LPARAM)axis[i]);
    SendMessageW(A.opts[O_CLIP_KEEP], CB_ADDSTRING, 0, (LPARAM)keep[i]);
  }
  SendMessageW(A.opts[O_SCULPT_MODE], CB_SETCURSEL, 0, 0);
  SendMessageW(A.opts[O_AXIS], CB_SETCURSEL, 1, 0);
  SendMessageW(A.opts[O_CLIP_KEEP], CB_SETCURSEL, 0, 0);
  window_value(A.opts[O_RADIUS], A.brush_radius);
  window_value(A.opts[O_STRENGTH], A.brush_strength);
  window_value(A.opts[O_ANGLE], A.rotate_step);
  for (int i = 0; i < 5; i++) {
    A.uv[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0,
                              10, 10, A.window, (HMENU)(INT_PTR)(2200 + i), A.instance, NULL);
    SendMessageW(A.uv[i], WM_SETFONT, (WPARAM)A.font, 0);
    SetWindowSubclass(A.uv[i], edit_shortcuts, 1, 0);
  }
  SetWindowSubclass(A.list, scene_proc, 2, 0);
}
