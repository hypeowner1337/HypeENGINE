/* PC-only lighting authoring. Included by the Win32 shell, never by XEX.
 * The modal worker owns an immutable snapshot. Parent commands/validation and
 * GL mesh compilation stay locked until it has joined, including on Cancel. */
static LevelEntity *selected_sun(void)
{
  LevelEntity *e = ed_entity(&A.doc, selected_id());
  return e && e->type == LE_SUN ? e : NULL;
}
static void lighting_refresh_state(void)
{
  if (A.light_revision == A.doc.revision && A.light_checked_bake == A.doc.level.bake) return;
  A.light_revision = A.doc.revision; A.light_checked_bake = A.doc.level.bake;
  A.light_current = lighting_current(&A.doc.level);
  A.dirty_geometry = true; /* even an undo/light edit must refresh the bake view */
}
static int lighting_row(void) { return (int)clampf(((float)A.height - 370) / 6, 46, 70); }
static void lighting_layout(void)
{
  bool sun = selected_sun() != NULL;
  for (int i = 0; i < L_COUNT; i++) if (A.light[i]) ShowWindow(A.light[i], sun ? SW_SHOW : SW_HIDE);
  if (!sun) return;
  for (int i = 0; i < P_COUNT; i++) ShowWindow(A.prop[i], i == P_NAME || (i >= P_X && i <= P_Z) ? SW_SHOW : SW_HIDE);
  for (int i = 0; i < 5; i++) ShowWindow(A.uv[i], SW_HIDE);
  int px = A.width - A.right + 10, inner = A.right - 30, col = (inner - 12) / 3;
  int four = (inner - 15) / 4, row = lighting_row(), top = 218;
  MoveWindow(A.prop[P_NAME], px, top + 16, inner, 25, TRUE);
  for (int i = 0; i < 3; i++) {
    MoveWindow(A.prop[P_X + i], px + i * (col + 6), top + row + 16, col, 25, TRUE);
    MoveWindow(A.light[L_DX + i], px + i * (col + 6), top + row * 2 + 16, col, 25, TRUE);
    MoveWindow(A.light[L_SR + i], px + i * (four + 5), top + row * 3 + 16, four, 25, TRUE);
    MoveWindow(A.light[L_AR + i], px + i * (four + 5), top + row * 4 + 16, four, 25, TRUE);
  }
  MoveWindow(A.light[L_SI], px + 3 * (four + 5), top + row * 3 + 16, four, 25, TRUE);
  MoveWindow(A.light[L_AI], px + 3 * (four + 5), top + row * 4 + 16, four, 25, TRUE);
  MoveWindow(A.light[L_SCALE], px, top + row * 5 + 16, inner, 25, TRUE);
  MoveWindow(A.light[L_AIM], px, top + row * 6, inner, 30, TRUE);
  MoveWindow(A.light[L_APPLY], px, top + row * 6 + 56, inner, 32, TRUE);
}
static bool lighting_properties(void)
{
  LevelEntity *e = selected_sun(); if (!e) return false;
  A.refreshing = true;
  wchar_t name[256]; utf8_to_wide(e->name, name, 256); SetWindowTextW(A.prop[P_NAME], name);
  EnableWindow(A.prop[P_NAME], TRUE);
  for (int k = 0; k < 3; k++) {
    EnableWindow(A.prop[P_X + k], TRUE); set_num(P_X + k, e->pos[k]);
    window_value(A.light[L_DX + k], e->direction[k]); window_value(A.light[L_SR + k], e->color[k]);
    window_value(A.light[L_AR + k], A.doc.level.ambient_color[k]);
  }
  window_value(A.light[L_SI], e->intensity); window_value(A.light[L_AI], A.doc.level.ambient_intensity);
  window_value(A.light[L_SCALE], A.doc.level.lightmap_scale);
  A.refreshing = false; InvalidateRect(A.window, NULL, FALSE); return true;
}
static bool lighting_inspector(HDC dc)
{
  if (!selected_sun()) return false;
  int px = A.width - A.right + 10, inner = A.right - 30, row = lighting_row(), top = 218;
  RECT r = { A.width - A.right, 180, A.width, A.height - 45 }; fill(dc, r, COL_PANEL);
  text(dc, A.bold, px, 184, inner, 25, COL_TEXT, L"SUN / STATIC LIGHTING");
  const wchar_t *labels[] = { L"NAME / INFINITE DIRECTIONAL LIGHT", L"ARROW ANCHOR   X   Y   Z   (m)",
    L"LIGHT TRAVEL DIRECTION   X   Y   Z", L"SUN: R  G  B (0..1) / INTENSITY (0..4)",
    L"AMBIENT: R  G  B / INTENSITY", L"LIGHTMAP METRES / LUXEL (.125..4)" };
  for (int i = 0; i < 6; i++) text(dc, A.small, px, top + row * i - 2, inner, 17, i == 3 || i == 4 ? COL_ACCENT : COL_MUTED, labels[i]);
  text(dc, A.small, px, top + row * 6 + 32, inner, 20, A.light_current ? COL_GREEN : COL_ACCENT,
       A.light_current ? L"Baked result is current" : L"Lighting > Bake required");
  return true;
}
/* Keep exact binary32 input when the user did not change a displayed value.
 * Seven-digit compact RGB fields must not silently round lighting on Apply. */
static bool lighting_number(int field, float original, float *out)
{
  wchar_t shown[64], current[96]; swprintf(shown, 64, L"%.7g", (double)original);
  GetWindowTextW(A.light[field], current, 96);
  if (!wcscmp(shown, current)) { *out = original; return true; }
  return window_number(A.light[field], out);
}

static bool lighting_apply(void)
{
  A.light_apply_ok = false;
  LevelEntity *sun = selected_sun(); if (!sun) return false;
  float direction[3], color[3], ambient[3], position[3], si, ai, scale;
  for (int k = 0; k < 3; k++) {
    if (!lighting_number(L_DX + k, sun->direction[k], &direction[k]) || !lighting_number(L_SR + k, sun->color[k], &color[k]) ||
        !lighting_number(L_AR + k, A.doc.level.ambient_color[k], &ambient[k]) || !get_num(P_X + k, &position[k])) {
      error_message("Sun: enter finite decimal values"); return true;
    }
  }
  if (!lighting_number(L_SI, sun->intensity, &si) || !lighting_number(L_AI, A.doc.level.ambient_intensity, &ai) ||
      !lighting_number(L_SCALE, A.doc.level.lightmap_scale, &scale) || dot3(direction, direction) < 1e-8f) {
    error_message("Sun: nonzero direction, finite intensity and lightmap scale required"); return true;
  }
  if (memcmp(direction, sun->direction, sizeof direction)) norm3(direction);
  wchar_t name[256]; char utf[1024]; GetWindowTextW(A.prop[P_NAME], name, 256);
  if (!wide_to_utf8(name, utf, sizeof utf) || strlen(utf) >= LEVEL_NAME_SIZE) {
    error_message("Sun name is limited to 63 UTF-8 bytes"); return true;
  }
  if (!ed_begin(&A.doc)) { error_message("Not enough memory for Undo"); return true; }
  memcpy(sun->direction, direction, sizeof direction); memcpy(sun->color, color, sizeof color);
  memcpy(sun->pos, position, sizeof position); sun->intensity = si; strcpy(sun->name, utf);
  memcpy(A.doc.level.ambient_color, ambient, sizeof ambient);
  A.doc.level.ambient_intensity = ai; A.doc.level.lightmap_scale = scale;
  LevelError error;
  if (!level_validate(&A.doc.level, &error)) { ed_cancel(&A.doc); level_error(&error); return true; }
  ed_commit(&A.doc); A.light_apply_ok = true; changed(true); SetFocus(A.canvas);
  set_message(L"Sun / Ambient applied. Arrow is light travel; location is only a handle. Lighting > Bake updates static shadows.");
  return true;
}
static bool lighting_point_at(const EdView *v, int x, int y)
{
  if (!A.aim_sun) return false;
  LevelEntity *sun = ed_entity(&A.doc, A.aim_sun);
  if (!sun || sun->type != LE_SUN) { A.aim_sun = 0; return false; }
  float o[3], d[3], target[3], best = 1e30f; ev_ray(v, (float)x, (float)y, o, d);
  for (int i = 0; i < A.doc.level.brush_count; i++) {
    const LevelBrush *b = &A.doc.level.brushes[i]; float distance;
    if (b->hidden || !ed_visible(&A.doc, b->id)) continue;
    if (geo_pick(b, level_displacement_const(&A.doc.level, b->id), level_convex_const(&A.doc.level, b->id),
                 o, d, &distance, NULL) && distance < best) best = distance;
  }
  if (best < 1e29f) for (int k = 0; k < 3; k++) target[k] = o[k] + d[k] * best;
  else {
    float plane[3] = { sun->pos[0], A.work_y, sun->pos[2] }, normal[3] = {0, 1, 0};
    if (v->type == ED_FRONT) { normal[1] = 0; normal[2] = 1; plane[2] = sun->pos[2]; }
    if (v->type == ED_SIDE) { normal[1] = 0; normal[0] = 1; plane[0] = sun->pos[0]; }
    if (!ev_plane(v, (float)x, (float)y, plane, normal, target)) {
      set_message(L"Point At: click geometry or a work plane; Escape cancels."); return true;
    }
  }
  if (!ed_begin(&A.doc)) return true;
  if (!lighting_aim(sun, target)) { ed_cancel(&A.doc); set_message(L"Point At: target is too close to the Sun arrow anchor."); return true; }
  ed_commit(&A.doc); A.aim_sun = 0; changed(true);
  set_message(L"Sun aimed at the clicked point. Direction is global, with no falloff. Lighting > Bake to update shadows.");
  return true;
}
static void lighting_arrow(const LevelEntity *sun)
{
  float end[3], a[3], reference[3] = {0, 1, 0};
  if (fabsf(sun->direction[1]) > .9f) { reference[0] = 1; reference[1] = 0; }
  cross3(sun->direction, reference, a); norm3(a);
  for (int k = 0; k < 3; k++) end[k] = sun->pos[k] + sun->direction[k] * 3;
  glBegin(GL_LINES); glVertex3fv(sun->pos); glVertex3fv(end);
  for (int side = -1; side <= 1; side += 2) {
    float p[3]; for (int k = 0; k < 3; k++) p[k] = end[k] - sun->direction[k] * .6f + a[k] * side * .3f;
    glVertex3fv(end); glVertex3fv(p);
  }
  glEnd();
}
static void lighting_build_preview(void)
{
  A.light_usable = false;
  bool was_current = A.light_current; A.light_current = lighting_current(&A.doc.level);
  if (was_current != A.light_current) InvalidateRect(A.window, NULL, FALSE);
  if (!A.light_current) return;
  if (!world_build_level(&A.doc.level)) { A.light_current = false; InvalidateRect(A.window, NULL, FALSE); return; }
  unsigned width, height; const uint32_t *src = game_lightmap_pixels(&width, &height);
  if (!src) { A.light_current = false; InvalidateRect(A.window, NULL, FALSE); set_message(L"Baked mesh topology differs from this engine. Lighting > Bake required."); return; }
  if (!A.preview_lighting) return; /* freshness still checks the actual mesh */
  unsigned char *rgba = malloc((size_t)width * height * 4);
  if (!rgba) { set_message(L"Not enough memory to upload editor lightmap preview; bake remains saved."); return; }
  for (unsigned i = 0; i < width * height; i++) {
    rgba[i * 4] = (unsigned char)(src[i] >> 16); rgba[i * 4 + 1] = (unsigned char)(src[i] >> 8);
    rgba[i * 4 + 2] = (unsigned char)src[i]; rgba[i * 4 + 3] = 255;
  }
  glBindTexture(GL_TEXTURE_2D, A.light_texture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba); free(rgba);
  LightMesh mesh; world_light_mesh(&mesh);
  static const int order[6] = {0, 1, 2, 0, 2, 3};
  for (int pass = 0; pass < 3; pass++) {
    glNewList(A.lists + 3 + (GLuint)pass, GL_COMPILE); glBegin(GL_TRIANGLES);
    for (uint32_t q = 0; q < mesh.quad_count; q++) {
      bool decal = mesh.directions[q] == 7;
      if ((pass == 2) != decal || (pass == 1 && !A.doc.level.bake->charts[q].w)) continue;
      if (mesh.owners[q] ? !ed_visible(&A.doc, mesh.owners[q]) : !A.show_details || !(A.doc.visible_groups & 1)) continue;
      for (int j = 0; j < 6; j++) {
        const GameVertex *vertex = &mesh.vertices[q * 4 + (unsigned)order[j]];
        if (pass == 1) { glColor3f(1, 1, 1); glTexCoord2fv(vertex->light_uv); }
        else { glColor4fv(vertex->color); glTexCoord2fv(vertex->uv); }
        glVertex3fv(vertex->pos);
      }
    }
    glEnd(); glEndList();
  }
  A.light_usable = true;
}
static void lighting_draw_preview(void)
{
  glShadeModel(GL_SMOOTH);
  glBindTexture(GL_TEXTURE_2D, A.atlas[0]); glCallList(A.lists + 3);
  /* GL 1.1, no multitexture/modern GPU requirement. src*dst + dst*src
   * decodes the irradiance/2 atlas exactly once, at the same triangle depth. */
  glEnable(GL_TEXTURE_2D); glEnable(GL_BLEND); glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
  glDepthFunc(GL_EQUAL); glDepthMask(GL_FALSE);
  glBindTexture(GL_TEXTURE_2D, A.light_texture); glCallList(A.lists + 4);
  glDepthMask(GL_TRUE); glDepthFunc(GL_LEQUAL); glDisable(GL_BLEND);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
  glBindTexture(GL_TEXTURE_2D, A.atlas[1]); glCallList(A.lists + 5);
  glDepthMask(GL_TRUE); glDisable(GL_BLEND); glShadeModel(GL_FLAT);
}

typedef struct {
  Level level; LevelBake *result; HANDLE thread; HWND window, label, bar, cancel_button;
  volatile LONG cancel, percent, phase; bool finished, success; char message[512];
} LightingJob;
static LightingJob LightJob;
static bool lighting_busy(void) { return LightJob.thread != NULL; }
static void lighting_cancel_job(void) { InterlockedExchange(&LightJob.cancel, 1); }
static bool lighting_job_progress(void *context, const char *phase, uint32_t done, uint32_t total)
{
  LightingJob *job = context; int index = !strcmp(phase, "Mesh") ? 0 : !strcmp(phase, "Triangles") ? 1 :
    !strcmp(phase, "BVH") ? 2 : !strcmp(phase, "Luxels") ? 3 : 4;
  int base[] = {0, 5, 10, 20, 100}, span[] = {5, 5, 10, 79, 0};
  LONG percent = base[index] + (LONG)((uint64_t)done * (unsigned)span[index] / (total ? total : 1));
  InterlockedExchange(&job->phase, index); InterlockedExchange(&job->percent, percent);
  return InterlockedCompareExchange(&job->cancel, 0, 0) == 0;
}
static DWORD WINAPI lighting_worker(void *context)
{
  LightingJob *job = context;
  job->success = lighting_bake(&job->level, &job->result, lighting_job_progress, job, job->message, sizeof job->message);
  return 0;
}
static LRESULT CALLBACK lighting_progress_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
  (void)lp;
  if (msg == WM_CREATE) {
    LightJob.label = CreateWindowW(L"STATIC", L"Preparing engine mesh...", WS_CHILD | WS_VISIBLE, 20, 20, 480, 50, h, NULL, A.instance, NULL);
    LightJob.bar = CreateWindowW(PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE, 20, 78, 480, 22, h, NULL, A.instance, NULL);
    LightJob.cancel_button = CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 380, 116, 120, 30, h, (HMENU)IDCANCEL, A.instance, NULL);
    SendMessageW(LightJob.label, WM_SETFONT, (WPARAM)A.font, 0); SendMessageW(LightJob.cancel_button, WM_SETFONT, (WPARAM)A.font, 0);
    SetTimer(h, 1, 40, NULL); return 0;
  }
  if (msg == WM_TIMER) {
    static const wchar_t *phases[] = { L"Engine mesh", L"Shadow triangles", L"Shadow BVH", L"Lighting / static occlusion", L"Complete" };
    LONG phase = InterlockedCompareExchange(&LightJob.phase, 0, 0), percent = InterlockedCompareExchange(&LightJob.percent, 0, 0);
    wchar_t label[256]; swprintf(label, 256, L"%ls - %ld%%\r\n%ls", phases[phase], percent,
       InterlockedCompareExchange(&LightJob.cancel, 0, 0) ? L"Cancelling safely; waiting for worker..." : L"Sun + point-light shadows + ambient/AO. No multi-bounce GI.");
    SetWindowTextW(LightJob.label, label); SendMessageW(LightJob.bar, PBM_SETPOS, (WPARAM)percent, 0);
    if (LightJob.thread && WaitForSingleObject(LightJob.thread, 0) == WAIT_OBJECT_0) {
      LightJob.finished = true; KillTimer(h, 1); DestroyWindow(h);
    }
    return 0;
  }
  if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
    lighting_cancel_job(); EnableWindow(LightJob.cancel_button, FALSE); return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
static void lighting_start_bake(void)
{
  if (lighting_busy()) return;
  stop_look(); if (A.drag.mode != DRAG_NONE) end_drag(true);
  if (!lighting_sun(&A.doc.level)) { set_message(L"Lighting > Add / select Sun first."); return; }
  /* Commit typed values before taking the worker snapshot, not after it. */
  if (selected_sun()) { lighting_apply(); if (!A.light_apply_ok) return; }
  memset(&LightJob, 0, sizeof LightJob); level_init(&LightJob.level);
  if (!level_clone(&LightJob.level, &A.doc.level, true)) { error_message("Not enough memory for bake snapshot"); return; }
  WNDCLASSW wc = {0}; wc.hInstance = A.instance; wc.lpszClassName = L"PanelkaLightingBake";
  wc.lpfnWndProc = lighting_progress_proc; wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); RegisterClassW(&wc);
  RECT r; GetWindowRect(A.window, &r);
  LightJob.window = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, L"PANELKA - Bake static lighting",
    WS_CAPTION | WS_SYSMENU, (r.left + r.right) / 2 - 270, (r.top + r.bottom) / 2 - 100, 540, 200, A.window, NULL, A.instance, NULL);
  if (!LightJob.window) { level_free(&LightJob.level); error_message("Cannot create bake progress window"); return; }
  LightJob.thread = CreateThread(NULL, 0, lighting_worker, &LightJob, 0, NULL);
  if (!LightJob.thread) { DestroyWindow(LightJob.window); level_free(&LightJob.level); error_message("Cannot start bake worker"); return; }
  EnableWindow(A.window, FALSE); ShowWindow(LightJob.window, SW_SHOW); SetFocus(LightJob.cancel_button);
  MSG msg; bool quit = false;
  while (!LightJob.finished && GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) lighting_cancel_job();
    TranslateMessage(&msg); DispatchMessageW(&msg);
  }
  if (!LightJob.finished) { quit = true; lighting_cancel_job(); }
  WaitForSingleObject(LightJob.thread, INFINITE); CloseHandle(LightJob.thread); LightJob.thread = NULL;
  EnableWindow(A.window, TRUE); SetForegroundWindow(A.window); wake_viewport();
  if (LightJob.cancel) { LightJob.success = false; strcpy(LightJob.message, "Bake cancelled; old bake and document kept"); }
  if (LightJob.success && LightJob.result && ed_begin(&A.doc)) {
    lighting_bake_release(A.doc.level.bake); A.doc.level.bake = LightJob.result; LightJob.result = NULL;
    ed_commit(&A.doc); A.preview_lighting = true; changed(true);
  } else if (LightJob.success) strcpy(LightJob.message, "Not enough memory to publish bake / Undo; old bake kept");
  lighting_bake_release(LightJob.result); LightJob.result = NULL; level_free(&LightJob.level);
  wchar_t report[512]; utf8_to_wide(LightJob.message, report, 512); set_message(report);
  fprintf(stderr, "EDITOR LIGHTING: %s\n", LightJob.message); fflush(stderr); SetFocus(A.canvas);
  if (quit) PostQuitMessage(0);
}
static bool lighting_command(int id)
{
  if (lighting_busy()) return true;
  if (id >= 2300 && id < 2300 + L_COUNT) {
    int control = id - 2300;
    if (control == L_APPLY) lighting_apply();
    else if (control == L_AIM) command(C_SUN_AIM);
    return true;
  }
  if (id == C_SUN) {
    const LevelEntity *sun = lighting_sun(&A.doc.level);
    A.tool = TOOL_MOVE;
    if (sun) select_id(sun->id, false);
    else {
      float center[3]; creation_center(center); center[1] += 4;
      if (ed_make_entity(&A.doc, LE_SUN, center)) changed(true);
      else error_message("Cannot add Sun: entity/memory budget exceeded");
    }
    set_message(L"Sun selected. Set Sun / Ambient on the right; Point At clicks a target; Lighting > Bake creates shadows."); return true;
  }
  if (id == C_SUN_AIM) {
    LevelEntity *sun = selected_sun();
    if (!sun) { command(C_SUN); sun = selected_sun(); }
    if (sun) { A.aim_sun = sun->id; set_message(L"POINT AT: click geometry or a work plane. Arrow shows light travel. Escape cancels."); SetFocus(A.canvas); }
    return true;
  }
  if (id == C_BAKE) { lighting_start_bake(); return true; }
  if (id == C_BAKED_PREVIEW) {
    A.preview_lighting = !A.preview_lighting; changed(true);
    set_message(A.preview_lighting ? L"Baked preview ON (only when current). XEX uses the same saved atlas; fog/flashlight/retro are game post-effects."
                                   : L"Baked preview OFF: ordinary authoring shading. Saved lighting and XEX output are unchanged."); return true;
  }
  return false;
}
static void lighting_controls(void)
{
  for (int i = 0; i < L_COUNT; i++) {
    bool button = i == L_AIM || i == L_APPLY;
    A.light[i] = control(button ? L"BUTTON" : L"EDIT", i == L_AIM ? L"Направить / Point At..." : i == L_APPLY ? L"Apply Sun / Ambient" : L"",
      WS_TABSTOP | (button ? BS_PUSHBUTTON : ES_AUTOHSCROLL), 2300 + i);
    if (!button) SendMessageW(A.light[i], EM_LIMITTEXT, 31, 0);
    ShowWindow(A.light[i], SW_HIDE);
  }
}
