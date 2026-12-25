/* PANELKA World Editor: native Windows x64 shell + OpenGL 1.1 authoring view.
 * This file is NEVER part of the Xbox target. Xbox still uses main_xsdk.c,
 * XSDK's Xenos GPU API and the title shaders. No external PC DLLs required. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <objbase.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "model.h"
#include "view.h"
#ifdef EV_BREAK
#undef EV_BREAK /* Win32 serial-port macro collides with the game event enum. */
#endif
#ifdef near
#undef near /* Win16 compatibility macro; Pickup.near is an ordinary member. */
#endif
#include "asset_browser.h"
#include "assets.h"
#include "assets_win.h"
#include "poly.h"
#include "version.h"
#include "world.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#define COL_BG RGB(23,27,33)
#define COL_PANEL RGB(29,34,41)
#define COL_FIELD RGB(39,45,54)
#define COL_BORDER RGB(53,61,72)
#define COL_TEXT RGB(221,226,232)
#define COL_MUTED RGB(135,148,164)
#define COL_ACCENT RGB(242,183,76)
#define COL_GREEN RGB(119,205,162)
#define HEADER 26

#include "commands.h"
enum { TOOL_MOVE, TOOL_SCALE, TOOL_BLOCK, TOOL_SCULPT, TOOL_ROTATE, TOOL_CLIP, TOOL_VERTEX, TOOL_FACE };
enum { L_DX, L_DY, L_DZ, L_SR, L_SG, L_SB, L_SI, L_AR, L_AG, L_AB, L_AI, L_SCALE, L_AIM, L_APPLY, L_COUNT };
enum { O_RADIUS, O_STRENGTH, O_SCULPT_MODE, O_AXIS, O_ANGLE, O_CLIP_KEEP, O_COUNT };
enum {
  DRAG_NONE,
  DRAG_MOVE,
  DRAG_SCALE,
  DRAG_CREATE,
  DRAG_PAN,
  DRAG_MARQUEE,
  DRAG_SCULPT,
  DRAG_ROTATE,
  DRAG_VERTEX,
  DRAG_CLIP,
  DRAG_BRUSH
};
typedef struct { RECT rect; int command; const wchar_t *text; } Button;
typedef struct {
  HINSTANCE instance;
  HWND window, canvas, list, filter, tooltip, prop[P_COUNT], opts[O_COUNT], uv[5], light[L_COUNT];
  HFONT font,small,bold,title,mono;
  HBRUSH panel_brush,field_brush;
  HDC dc; HGLRC rc;
  GLuint atlas[3],lists,font_list,light_texture;
  bool preview_lighting, light_current, light_usable, light_apply_ok;
  uint64_t light_revision; LevelBake *light_checked_bake;
  uint32_t aim_sun;
  bool sky_preview,assets_loaded;
  LevelTexture loaded_textures[LEVEL_MAX_TEXTURES];
  int loaded_texture_count;
  char loaded_sky[LEVEL_ASSET_PATH];float loaded_sky_yaw;
  wchar_t loaded_asset_map[32768];
  EdDocument doc;
  EdView views[4];
  int width,height,canvas_w,canvas_h,left,right,active,maximized,tool;
  bool ready,dirty_gl,dirty_geometry,refreshing,show_grid,show_details,show_colliders,textured,cutaway;
  bool right_mouse,keys[256];
  float work_y;
  wchar_t path[32768],message[512],filter_text[128];
  Button buttons[96];
  int button_count;
  int category, face_index, rotate_axis, sculpt_mode, clip_keep, paint_material;
  uint32_t face_id, vertex_id;
  bool vertex_selected[POLY_MAX_VERTS], radius_brush, sculpt_hit, clip_ready;
  float brush_radius, brush_strength, rotate_step, sculpt_position[3], clip_a[3], clip_b[3], clip_normal[3],
      clip_distance;
  int material_initial,kind_initial;
  struct {
    int mode,view,axis,corner,start_x,start_y,last_x,last_y,vx,vz;
    uint32_t brush_id;float sculpt_scale,sculpt_radius;
    float lo[3],hi[3],center[3],point[3],normal[3],length;
    float preview_lo[3], preview_hi[3];
    bool additive, invalid;
  } drag;
} App;
static App A;

static void refresh_list(void);
static void refresh_properties(void);
static void changed(bool geometry);
static void command(int id);
static void render(void);
static void layout(void);
static bool save_document(bool choose);
static void refresh_materials(void);
static void reload_assets(void);
static void upload_preview_textures(void);
static void deploy_document(void);
static void import_image(bool sky);
static bool ask_number(const wchar_t *title,const wchar_t *label,const wchar_t *help,float initial,float *result);
static void paint_ribbon(HDC dc);
static void paint_inspector(HDC dc);
static void advanced_layout(void);
static bool advanced_properties(void);
static bool advanced_apply(void);
static bool advanced_command(int id);
static bool advanced_down(const EdView *v, int index, int x, int y);
static bool advanced_move(int x, int y);
static bool advanced_up(int x, int y);
static bool advanced_notification(int id, int notice);
static void advanced_draw(const EdView *v);
static void advanced_controls(void);
static void advanced_enter(HWND field);
static uint32_t pick_at(const EdView *v, int x, int y);
static int view_at(int x, int y);
static void assign_material(int material);
static void end_drag(bool cancel);
static void stop_look(void);
static LRESULT CALLBACK scene_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);
static bool lighting_properties(void);
static void lighting_layout(void);
static bool lighting_inspector(HDC dc);
static bool lighting_apply(void);
static void lighting_refresh_state(void);
static void lighting_build_preview(void);
static void lighting_draw_preview(void);
static void lighting_arrow(const LevelEntity *sun);
static bool lighting_point_at(const EdView *v, int x, int y);
static bool lighting_busy(void);
static void lighting_cancel_job(void);
static void lighting_controls(void);
static bool lighting_command(int id);
static HWND control(const wchar_t *type, const wchar_t *label, DWORD style, int id);
static const wchar_t *button_help(int id);
static void tooltip_rect(int id, RECT r);
static void set_message(const wchar_t *text)
{
  wcsncpy(A.message,text,511); A.message[511]=0;
  if(A.window) InvalidateRect(A.window,NULL,FALSE);
}
static void utf8_to_wide(const char *s,wchar_t *out,int cap)
{
  if(!MultiByteToWideChar(CP_UTF8,0,s,-1,out,cap)) out[0]=0;
}
static bool wide_to_utf8(const wchar_t *s,char *out,int cap)
{
  if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,out,cap,NULL,NULL)) {out[0]=0;return false;}
  return true;
}
/* Native modal windows can invalidate an otherwise idle double-buffered GL
 * child. Repaint after they close (including cancel), not only after an edit. */
static void wake_viewport(void)
{
  A.dirty_gl=true;
  if(A.canvas)InvalidateRect(A.canvas,NULL,FALSE);
}
static int modal_message(HWND owner,const wchar_t *message,const wchar_t *title,UINT flags)
{
  int result=MessageBoxW(owner,message,title,flags);wake_viewport();return result;
}
static void error_message(const char *text)
{
  wchar_t w[768]; utf8_to_wide(text,w,768);
  set_message(w); modal_message(A.window,w,L"PANELKA - map error",MB_OK|MB_ICONWARNING);
}
static void level_error(const LevelError *e)
{
  char b[320]; level_error_text(e,b,sizeof b); error_message(b);
}
static void text(HDC dc,HFONT font,int x,int y,int w,int h,COLORREF color,const wchar_t *s)
{
  HGDIOBJ old=SelectObject(dc,font); SetTextColor(dc,color); SetBkMode(dc,TRANSPARENT);
  RECT r={x,y,x+w,y+h}; DrawTextW(dc,s,-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
  SelectObject(dc,old);
}
static void fill(HDC dc,RECT r,COLORREF color)
{
  HBRUSH b=CreateSolidBrush(color); FillRect(dc,&r,b); DeleteObject(b);
}
static void line(HDC dc,int x,int y,int x2,int y2,COLORREF color)
{
  HPEN p=CreatePen(PS_SOLID,1,color); HGDIOBJ old=SelectObject(dc,p);
  MoveToEx(dc,x,y,NULL); LineTo(dc,x2,y2); SelectObject(dc,old); DeleteObject(p);
}
static void add_button(HDC dc,int x,int y,int w,int h,int id,const wchar_t *label,bool selected,bool accent)
{
  RECT r={x,y,x+w,y+h};
  if (A.button_count < 96)
    A.buttons[A.button_count++] = (Button){r, id, label};
  tooltip_rect(id, r);
  fill(dc,r,accent?COL_ACCENT:selected?RGB(66,55,37):RGB(37,43,51));
  if(selected) {RECT edge={x,y+h-2,x+w,y+h};fill(dc,edge,COL_ACCENT);}
  text(dc,A.bold,x+12,y,w-18,h,accent?COL_BG:selected?COL_ACCENT:COL_TEXT,label);
}
static const wchar_t *tool_name(void)
{
  if (A.aim_sun) return L"SUN POINT AT / click geometry or a work plane; Escape cancels";
  switch (A.tool) {
  case TOOL_SCULPT:
    return A.radius_brush ? L"SCULPT / radius brush: drag up/down; one Undo per stroke"
                          : L"POINT EDIT / drag a yellow vertex; Shift: wide; V: Subdivide";
  case TOOL_ROTATE:
    return L"ROTATE / drag horizontally; angle/axis above; Shift: free angle";
  case TOOL_CLIP:
    return L"CLIP / draw a line in 2D; Enter: cut; Escape: cancel plane";
  case TOOL_VERTEX:
    return L"VERTEX / click vertex or edge; Ctrl: add; drag in the view plane";
  case TOOL_FACE:
    return L"FACE EDIT / click one surface; edit its material and UV at right";
  case TOOL_BLOCK:
    return L"BLOCK / draw in Top, Front or Side; W: Move";
  case TOOL_SCALE:
    return L"SCALE / corner handles in 2D or XYZ gizmo in 3D";
  default:
    return L"MOVE / select and drag; Ctrl: multi-select; F: frame selection";
  }
}
static void update_title(void)
{
  const wchar_t *name=A.path[0]?A.path:L"Untitled.pmap";
  for(const wchar_t *p=name;*p;p++) if(*p==L'\\'||*p==L'/') name=p+1;
  wchar_t title[512]; swprintf(title,512,L"%ls%ls - PANELKA World Editor %hs",ed_dirty(&A.doc)?L"* ":L"",name,PANELKA_VERSION);
  SetWindowTextW(A.window,title);
}
static void changed(bool geometry)
{
  lighting_refresh_state();
  if(geometry) A.dirty_geometry=true;
  A.dirty_gl=true;
  if (A.paint_material >= LEVEL_TEXTURE_FIRST && !level_texture(&A.doc.level, A.paint_material))
    A.paint_material = 3;
  layout();
  update_title(); refresh_materials(); refresh_list(); refresh_properties();reload_assets();
  InvalidateRect(A.window,NULL,FALSE);
}
static bool ctrl(void) {return (GetKeyState(VK_CONTROL)&0x8000)!=0;}
static bool shift(void) {return (GetKeyState(VK_SHIFT)&0x8000)!=0;}
static uint32_t selected_id(void) {return A.doc.selected_count==1?A.doc.selected[0]:0;}
static void select_id(uint32_t id,bool additive)
{
  ed_select(&A.doc,id,additive); changed(false);
}

static void layout_views(void)
{
  if(A.canvas_w<4||A.canvas_h<4) return;
  int w=A.canvas_w,h=A.canvas_h;
  for(int i=0;i<4;i++) {
    EdView *v=&A.views[i];
    if(A.maximized>=0) {
      v->x=1;v->y=HEADER;v->width=w-2;v->height=h-HEADER-1;
      if(i!=A.maximized) v->width=v->height=0;
    } else {
      int xx=(i%2)*(w/2),yy=(i/2)*(h/2);
      v->x=xx+1;v->y=yy+HEADER;v->width=(i%2?w-w/2:w/2)-2;
      v->height=(i/2?h-h/2:h/2)-HEADER-1;
    }
  }
  A.dirty_gl=true;
}
static int iy(int y)
{
  float scale = fminf(1.0f, fmaxf(0.55f, ((float)A.height - 300.0f) / 590.0f));
  return 215 + (int)roundf(((float)y - 145.0f) * scale);
}

static void layout(void)
{
  if(!A.window) return;
  RECT c; GetClientRect(A.window,&c); A.width=c.right;A.height=c.bottom;
  A.left=236;A.right=288;
  int x = A.left, y = 180, w = A.width - A.left - A.right - 10, h = A.height - y - 98;
  if(w<240) w=240;
  if(h<240) h=240;
  MoveWindow(A.canvas,x,y,w,h,TRUE); A.canvas_w=w;A.canvas_h=h;layout_views();
  MoveWindow(A.filter, 16, 217, A.left - 32, 28, TRUE);
  MoveWindow(A.list, 10, 321, A.left - 20, A.height - 415, TRUE);
  int px=A.width-A.right+10, inner=A.right-30, col=(inner-12)/3;
  MoveWindow(A.prop[P_NAME],px,iy(166),inner,27,TRUE);
  for(int i=0;i<3;i++) MoveWindow(A.prop[P_X+i],px+i*(col+6),iy(250),col,26,TRUE);
  for(int i=0;i<3;i++) MoveWindow(A.prop[P_W+i],px+i*(col+6),iy(315),col,26,TRUE);
  for(int i=0;i<3;i++) MoveWindow(A.prop[P_R+i],px+i*(col+6),iy(475),col,26,TRUE);
  MoveWindow(A.prop[P_MATERIAL],px,iy(389),inner,160,TRUE);
  MoveWindow(A.prop[P_KIND],px,iy(421),inner,160,TRUE);
  MoveWindow(A.prop[P_A],px,iy(543),(inner-8)/2,26,TRUE);
  MoveWindow(A.prop[P_BPARAM],px+(inner+8)/2,iy(543),(inner-8)/2,26,TRUE);
  MoveWindow(A.prop[P_C1],px,iy(585),inner/2,24,TRUE);
  MoveWindow(A.prop[P_C2],px+inner/2,iy(585),inner/2,24,TRUE);
  MoveWindow(A.prop[P_HINT],px,iy(637),inner,50,TRUE);
  MoveWindow(A.prop[P_APPLY],px,iy(701),inner,34,TRUE);
  advanced_layout(); lighting_layout();
  InvalidateRect(A.window,NULL,FALSE);
}
static void paint_main(HDC dc)
{
  RECT whole={0,0,A.width,A.height};fill(dc,whole,COL_BG);
  RECT header={0,0,A.width,55};fill(dc,header,RGB(20,24,29));
  RECT logo={16,11,50,45};fill(dc,logo,COL_ACCENT);text(dc,A.title,24,11,28,34,COL_BG,L"P");
  text(dc,A.title,63,9,170,23,COL_TEXT,L"PANELKA");
  text(dc,A.small,64,31,170,14,COL_MUTED,L"W O R L D   E D I T O R");
  if (A.tooltip)
    for (int i = 0; i < A.button_count; i++) {
      TOOLINFOW t = {.cbSize = sizeof t, .hwnd = A.window, .uId = (UINT_PTR)A.buttons[i].command};
      SendMessageW(A.tooltip, TTM_DELTOOLW, 0, (LPARAM)&t);
    }
  A.button_count=0;
  const wchar_t *menus[]={L"File",L"Edit",L"View",L"Create",L"Level",L"Lighting",L"Help"};
  int mx=247;
  for(int i=0;i<7;i++) {int mw=i==3?72:i==5?82:59;RECT r={mx,10,mx+mw,45};A.buttons[A.button_count++]=(Button){r,C_FILE_MENU+i,menus[i]};text(dc,A.font,mx+10,10,mw,35,COL_MUTED,menus[i]);mx+=mw;}
  text(dc,A.bold,A.width-212,13,198,28,COL_GREEN,L"XBOX 360  /  XSDK");
  line(dc,0,55,A.width,55,COL_BORDER);
  paint_ribbon(dc);
  text(dc, A.bold, 16, 184, 133, 25, COL_TEXT, L"SCENE");
  wchar_t count[96];swprintf(count,96,L"%d objects",A.doc.level.brush_count+A.doc.level.entity_count);
  text(dc, A.small, 133, 184, 92, 25, COL_MUTED, count);
  text(dc, A.small, 16, 251, A.left - 30, 18, COL_MUTED, L"VisGroups / editor only");
  const wchar_t *groups[] = {L"Geometry", L"Lights", L"Gameplay", L"Helpers"};
  for (int g = 0; g < 4; g++)
    add_button(dc, 16 + (g % 2) * 106, 273 + (g / 2) * 24, 100, 22, C_GROUP_GEOMETRY + g, groups[g],
               (A.doc.visible_groups & (1u << g)) != 0, false);
  text(dc, A.small, 16, A.height - 84, A.left - 30, 18, COL_MUTED,
       L"Eye / Lock: editor state, not game flags");
  text(dc, A.small, 16, A.height - 66, A.left - 30, 18, COL_MUTED, L"Double-click a name to frame");
  paint_inspector(dc);
  int by=A.height-87;
  RECT output={A.left,by,A.width-A.right-10,A.height-45};fill(dc,output,RGB(20,24,29));
  text(dc,A.small,A.left+12,by+2,75,17,COL_GREEN,L"OUTPUT");
  text(dc, A.small, A.left + 84, by + 2, output.right - A.left - 98, 17,
       !lighting_sun(&A.doc.level) || A.light_current ? COL_GREEN : COL_ACCENT,
       !lighting_sun(&A.doc.level) ? L"Lighting: LEGACY / add Sun to author static lightmaps"
         : A.light_current ? (A.preview_lighting ? L"Lighting: BAKED / CURRENT - preview ON" : L"Lighting: BAKED / CURRENT - preview OFF")
                           : A.doc.level.bake ? L"Lighting: STALE - REBAKE REQUIRED (old data not displayed)" : L"Lighting: NOT BAKED - Lighting > Bake");
  text(dc,A.font,A.left+12,by+20,output.right-A.left-24,22,COL_TEXT,A.message);
  RECT footer={0,A.height-36,A.width,A.height};fill(dc,footer,RGB(18,22,27));line(dc,0,A.height-36,A.width,A.height-36,COL_BORDER);
  text(dc,A.small,16,A.height-33,500,29,COL_MUTED,tool_name());
  wchar_t status[200];swprintf(status,200,L"%d selected   |   Grid %.3g m %ls   |   Work Y %.2f   |   %d / 4096 brushes",A.doc.selected_count,(double)A.doc.grid,A.doc.snap?L"SNAP":L"FREE",(double)A.work_y,A.doc.level.brush_count);
  text(dc,A.mono,A.width-708,A.height-33,692,29,COL_MUTED,status);
}

static const int materials[]={-1,0,1,2,3,4,5,32,33,34,35,36,38,40,48,50,51,52,53,54,55,56,63,200,201,202,203,300,301,302,303};
static const wchar_t *material_names[]={L"Keep per-face / special material",L"00  Concrete light",L"01  Concrete dark",L"02  Concrete weathered",L"03  Interior wall",L"04  Brick",L"05  Plaster",L"32  Tiled floor",L"33  Asphalt",L"34  Paving",L"35  Roofing",L"36  Ground",L"38  Stair tread",L"40  Wood",L"48  Rust",L"50  Metal",L"51  Red paint",L"52  Blue paint",L"53  Yellow paint",L"54  Green paint",L"55  Hazard",L"56  Red / white",L"63  Brass",L"200  Magnit sign",L"201  K&B sign",L"202  Svetofor sign",L"203  Direction sign",L"300  Panel facade",L"301  Panel facade 2",L"302  Khrushchevka",L"303  Distant facade"};
static void refresh_materials(void)
{
  if(!A.ready)return;
  SendMessageW(A.prop[P_MATERIAL],CB_RESETCONTENT,0,0);
  for(unsigned i=0;i<sizeof materials/sizeof materials[0];i++) {
    LRESULT row=SendMessageW(A.prop[P_MATERIAL],CB_ADDSTRING,0,(LPARAM)material_names[i]);
    SendMessageW(A.prop[P_MATERIAL],CB_SETITEMDATA,(WPARAM)row,materials[i]);
  }
  for(int i=0;i<A.doc.level.texture_count;i++) {
    const LevelTexture *t=&A.doc.level.textures[i];wchar_t name[128],label[180];utf8_to_wide(t->name,name,128);
    swprintf(label,180,L"%u  Imported / %ls",t->material,name);
    LRESULT row=SendMessageW(A.prop[P_MATERIAL],CB_ADDSTRING,0,(LPARAM)label);
    SendMessageW(A.prop[P_MATERIAL],CB_SETITEMDATA,(WPARAM)row,t->material);
  }
}
static void set_num(int control,float value)
{
  wchar_t w[64];swprintf(w,64,L"%.9g",(double)value);SetWindowTextW(A.prop[control],w);
}
static bool get_num(int control,float *value)
{
  wchar_t w[128];char b[256];GetWindowTextW(A.prop[control],w,128);
  return wide_to_utf8(w,b,sizeof b)&&level_parse_float(b,value);
}
static void refresh_properties(void)
{
  if(!A.ready) return;
  advanced_layout(); lighting_layout();
  if (lighting_properties()) return;
  if (advanced_properties())
    return;
  A.refreshing=true;
  uint32_t id=selected_id();LevelBrush *b=ed_brush(&A.doc,id);LevelEntity *e=ed_entity(&A.doc,id);
  bool any=A.doc.selected_count>0;
  for(int i=0;i<P_COUNT;i++) EnableWindow(A.prop[i],any);
  wchar_t name[256];utf8_to_wide(b?b->name:e?e->name:any?"Multiple objects":"Select an object",name,256);
  SetWindowTextW(A.prop[P_NAME],name);EnableWindow(A.prop[P_NAME],b||e);
  float lo[3],hi[3];ed_bounds(&A.doc,true,lo,hi);
  for(int k=0;k<3;k++) {set_num(P_X+k,e?e->pos[k]:(lo[k]+hi[k])*0.5f);set_num(P_W+k,hi[k]-lo[k]);EnableWindow(A.prop[P_W+k],any&&!e);}
  for(int k=0;k<3;k++) set_num(P_R+k,b?b->tint[k]:e&&e->type==LE_LIGHT?e->color[k]:1);
  int material=0;
  if(b) {
    bool same=true;for(int i=1;i<6;i++) if(b->tex[i]!=b->tex[0]) same=false;
    if(same) {
      int count=(int)SendMessageW(A.prop[P_MATERIAL],CB_GETCOUNT,0,0);
      for(int i=1;i<count;i++)if((int)SendMessageW(A.prop[P_MATERIAL],CB_GETITEMDATA,(WPARAM)i,0)==b->tex[0])material=i;
    }
  }
  SendMessageW(A.prop[P_MATERIAL],CB_SETCURSEL,(WPARAM)material,0);A.material_initial=material;
  EnableWindow(A.prop[P_MATERIAL],any&&(!e));
  SendMessageW(A.prop[P_KIND],CB_RESETCONTENT,0,0);
  if(b||(!e&&any)) {
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Box");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"Breakable boards (cart)");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"Moving train (+X)");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Ramp uphill +X");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Ramp uphill -X");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Ramp uphill +Z");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Ramp uphill -Z");
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)L"World / Displacement (top)");
    SendMessageW(A.prop[P_KIND], CB_ADDSTRING, 0, (LPARAM)L"World / Convex solid");
    A.kind_initial = b ? (b->shape == LS_CONVEX         ? 8
                          : b->shape == LS_DISPLACEMENT ? 7
                          : b->shape                    ? b->shape + 2
                                                        : b->kind)
                       : 0;
  } else {
    wchar_t type[80];utf8_to_wide(e?level_entity_name(e->type):"No selection",type,80);
    SendMessageW(A.prop[P_KIND],CB_ADDSTRING,0,(LPARAM)type);A.kind_initial=0;
  }
  SendMessageW(A.prop[P_KIND],CB_SETCURSEL,(WPARAM)A.kind_initial,0);EnableWindow(A.prop[P_KIND],any&&!e);
  float pa=0,pb=0;
  if(b) {pa=b->fine;pb=b->skip;}
  if(e) switch(e->type) {
    case LE_SPAWN:case LE_CHECKPOINT:pa=e->yaw*180.0f/(float)M_PI;break;
    case LE_LIGHT:pa=e->radius;pb=e->shaft_y;break;
    case LE_PICKUP:pa=(float)e->item;break;
    case LE_WAYPOINT:pa=(float)e->leg;break;
    case LE_GOAL:pa=(float)e->mode;break;
    default:break;
  }
  set_num(P_A,pa);set_num(P_BPARAM,pb);
  EnableWindow(A.prop[P_A],b||(e&&e->type!=LE_OBSERVER));EnableWindow(A.prop[P_BPARAM],b||(e&&e->type==LE_LIGHT));
  SetWindowTextW(A.prop[P_C1], e ? L"Light shaft" : L"Collision");
  SetWindowTextW(A.prop[P_C2], e ? L"Flicker" : L"Game invisible");
  SendMessageW(A.prop[P_C1],BM_SETCHECK,(WPARAM)(b?b->solid:e?e->shaft:0),0);
  SendMessageW(A.prop[P_C2],BM_SETCHECK,(WPARAM)(b?b->hidden:e?e->flicker:0),0);
  EnableWindow(A.prop[P_C1],b||(e&&e->type==LE_LIGHT));EnableWindow(A.prop[P_C2],b||(e&&e->type==LE_LIGHT));
  if(e&&e->type==LE_WAYPOINT) utf8_to_wide(e->text,name,256);
  else if(b) {
    const LevelDisplacement *grid=level_displacement_const(&A.doc.level,b->id);
    swprintf(name,256,L"#%u %hs%ls\r\nTextures: %u %u %u %u %u %u",b->id,geo_shape_name(b->shape),grid?L" / H: sculpt / V: Subdivide":L"",b->tex[0],b->tex[1],b->tex[2],b->tex[3],b->tex[4],b->tex[5]);
  }
  else if(e) swprintf(name,256,L"Entity #%u  |  %hs",e->id,level_entity_name(e->type));
  else swprintf(name,256,L"%d brushes / %d entities\r\n%d legacy detail quads preserved",A.doc.level.brush_count,A.doc.level.entity_count,A.doc.level.surface_count);
  SetWindowTextW(A.prop[P_HINT],name);SendMessageW(A.prop[P_HINT],EM_SETREADONLY,!(e&&e->type==LE_WAYPOINT),0);
  A.refreshing=false;InvalidateRect(A.window,NULL,FALSE);
}
static void refresh_list(void)
{
  if(!A.ready) return;
  A.refreshing=true;GetWindowTextW(A.filter,A.filter_text,128);
  LRESULT old_top=SendMessageW(A.list,LB_GETTOPINDEX,0,0);
  SendMessageW(A.list,WM_SETREDRAW,FALSE,0);SendMessageW(A.list,LB_RESETCONTENT,0,0);
  for(int group=0;group<2;group++) {
    int count=group?A.doc.level.entity_count:A.doc.level.brush_count;
    for(int i=0;i<count;i++) {
      uint32_t id=group?A.doc.level.entities[i].id:A.doc.level.brushes[i].id;
      const char *s=group?A.doc.level.entities[i].name:A.doc.level.brushes[i].name;
      wchar_t name[128],lower[128],query[128];utf8_to_wide(s,name,128);
      wcsncpy(lower,name,127);lower[127]=0;wcsncpy(query,A.filter_text,127);query[127]=0;
      CharLowerBuffW(lower,(DWORD)wcslen(lower));CharLowerBuffW(query,(DWORD)wcslen(query));
      if(query[0]&&!wcsstr(lower,query)) continue;
      if (!(ed_group(&A.doc, id) & A.doc.visible_groups))
        continue;
      LRESULT row=SendMessageW(A.list,LB_ADDSTRING,0,(LPARAM)name);
      if(row>=0) {
        SendMessageW(A.list,LB_SETITEMDATA,(WPARAM)row,(LPARAM)id);
        if(ed_selected(&A.doc,id)) SendMessageW(A.list,LB_SETSEL,TRUE,row);
      }
    }
  }
  if(old_top>=0)SendMessageW(A.list,LB_SETTOPINDEX,(WPARAM)old_top,0);
  SendMessageW(A.list,WM_SETREDRAW,TRUE,0);InvalidateRect(A.list,NULL,TRUE);A.refreshing=false;
}

/* -------------------------- OpenGL authoring view ----------------------- */
static void gl_color(float r,float g,float b) {glColor3f(r,g,b);}
static void gl_box(const float lo[3],const float hi[3])
{
  static const int edges[12][2]={{0,1},{0,2},{0,4},{1,3},{1,5},{2,3},{2,6},{3,7},{4,5},{4,6},{5,7},{6,7}};
  glBegin(GL_LINES);
  for(int e=0;e<12;e++) for(int j=0;j<2;j++) {
    int n=edges[e][j];glVertex3f(n&1?hi[0]:lo[0],n&2?hi[1]:lo[1],n&4?hi[2]:lo[2]);
  }
  glEnd();
}
static bool gl_shape_quad(const GeoQuad *q,void *ctx)
{
  const LevelBrush *b = ctx;
  int tex = q->mapped ? world_face_tile(b, q->face, q->material, q->repeat_u, q->repeat_v) : q->material;
  if (tex >= 300 && tex <= 303)
    tex = 16;
  int ax,ay,aw,ah;atlas_rect(tex,&ax,&ay,&aw,&ah);
  float du[3],dv[3];for(int k=0;k<3;k++){du[k]=(q->p[1][k]-q->p[0][k]+q->p[2][k]-q->p[3][k])*0.5f;dv[k]=(q->p[3][k]-q->p[0][k]+q->p[2][k]-q->p[1][k])*0.5f;}
  float su=sqrtf(dot3(du,du)),sv=sqrtf(dot3(dv,dv));
  bool disp=b->shape==LS_DISPLACEMENT;
  int nu=disp?1:(su<2.4f?1:(int)(su/3+0.5f))*b->fine,nv=disp?1:(sv<2.4f?1:(int)(sv/3+0.5f))*b->fine;
  if (q->mapped) {
    glBegin(GL_QUADS);
    for (int j = 0; j < 4; j++) {
      float light = 0.62f + 0.35f * fmaxf(0, q->normal[j][1]) + 0.12f * q->normal[j][0];
      glColor3f(b->tint[0] * light, b->tint[1] * light, b->tint[2] * light);
      glTexCoord2f((ax + 0.5f + q->uv[j][0] * (aw - 1)) / GAME_ATLAS_SIZE,
                   (ay + 0.5f + (1 - q->uv[j][1]) * (ah - 1)) / GAME_ATLAS_SIZE);
      glVertex3fv(q->p[j]);
    }
    glEnd();
    return true;
  }
  glBegin(GL_QUADS);
  for(int y=0;y<nv;y++)for(int x=0;x<nu;x++)for(int j=0;j<4;j++) {
    int cx=j==1||j==2,cy=j>=2;float u=(float)(x+cx)/nu,v=(float)(y+cy)/nv,p[3],n[3];
    for(int k=0;k<3;k++){
      p[k]=lerpf(lerpf(q->p[0][k],q->p[1][k],u),lerpf(q->p[3][k],q->p[2][k],u),v);
      n[k]=lerpf(lerpf(q->normal[0][k],q->normal[1][k],u),lerpf(q->normal[3][k],q->normal[2][k],u),v);
    }
    norm3(n);float light=0.62f+0.35f*fmaxf(0,n[1])+0.12f*n[0];
    glColor3f(b->tint[0]*light,b->tint[1]*light,b->tint[2]*light);
    float tu=disp?q->uv[j][0]:(float)((x%b->fine)+cx)/b->fine,tv=disp?q->uv[j][1]:(float)((y%b->fine)+cy)/b->fine;
    glTexCoord2f((ax+0.5f+tu*(aw-1))/GAME_ATLAS_SIZE,(ay+0.5f+(1-tv)*(ah-1))/GAME_ATLAS_SIZE);glVertex3fv(p);
  }
  glEnd();return true;
}
static bool gl_wire_quad(const GeoQuad *q,void *ctx)
{
  (void)ctx;glBegin(GL_LINE_LOOP);for(int j=0;j<4;j++)glVertex3fv(q->p[j]);glEnd();return true;
}
static void wire_brush(const LevelBrush *b)
{
  if(b->shape==LS_BOX){gl_box(b->min,b->max);return;}
  if (b->shape == LS_CONVEX) {
    const LevelConvex *p = level_convex_const(&A.doc.level, b->id);
    if (!p)
      return;
    for (int f = 0; f < p->face_count; f++) {
      glBegin(GL_LINE_LOOP);
      for (int j = 0; j < p->face[f].count; j++)
        glVertex3fv(p->vertex[p->face[f].index[j]]);
      glEnd();
    }
    return;
  }
  LevelBrush visible=*b;visible.skip=0;
  geo_visit_full(&visible, level_displacement_const(&A.doc.level, b->id),
                 level_convex_const(&A.doc.level, b->id), gl_wire_quad, NULL);
}

static void draw_brush(const LevelBrush *b)
{
  if (b->shape != LS_BOX || geo_has_uv(b)) {
    if (!geo_surface_visit(b, level_displacement_const(&A.doc.level, b->id),
                           level_convex_const(&A.doc.level, b->id), gl_shape_quad, (void *)b))
      set_message(L"Preview UV/mesh work limit reached. Increase texture scale and press F5.");
    return;
  }
  static const int na[]={0,0,1,1,2,2},ua[]={2,2,0,0,0,0},va[]={1,1,2,2,1,1};
  static const float ns[]={1,-1,1,-1,1,-1},us[]={-1,1,1,1,1,-1},vs[]={1,1,-1,1,1,1};
  for(int f=0;f<6;f++) {
    if(b->skip&(1u<<f)) continue;
    int tex=b->tex[f];if(tex>=300 && tex<=303) tex=tex==302?5:16;
    int ax,ay,aw,ah;atlas_rect(tex,&ax,&ay,&aw,&ah);
    float su=b->max[ua[f]]-b->min[ua[f]],sv=b->max[va[f]]-b->min[va[f]];
    bool sign=tex>=200 && tex<300;
    int nu=sign?1:(int)fmaxf(1,roundf(su/3)),nv=sign?1:(int)fmaxf(1,roundf(sv/3));
    if(nu>32)nu=32;
    if(nv>32)nv=32;
    float light=f==2?1.0f:f==3?0.48f:f==0||f==5?0.78f:0.66f;
    glColor3f(b->tint[0]*light,b->tint[1]*light,b->tint[2]*light);
    glBegin(GL_QUADS);
    for(int j=0;j<nv;j++)for(int i=0;i<nu;i++)for(int c=0;c<4;c++) {
      int cx=c==1||c==2,cy=c>=2;
      float u=(float)(i+cx)/(float)nu,v=(float)(j+cy)/(float)nv,p[3];
      p[na[f]]=ns[f]>0?b->max[na[f]]:b->min[na[f]];
      p[ua[f]]=us[f]>0?b->min[ua[f]]+su*u:b->max[ua[f]]-su*u;
      p[va[f]]=vs[f]>0?b->min[va[f]]+sv*v:b->max[va[f]]-sv*v;
      float fu=(float)cx*(sign||su>=2.4f?1.0f:su/3.0f),fv=(float)cy*(sign||sv>=2.4f?1.0f:sv/3.0f);
      glTexCoord2f(((float)ax+0.5f+fu*(aw-1))/1024.0f,((float)ay+0.5f+(1-fv)*(ah-1))/1024.0f);
      glVertex3fv(p);
    }
    glEnd();
  }
}
static void rebuild_geometry(void)
{
  glNewList(A.lists,GL_COMPILE);
  for (int i = 0; i < A.doc.level.brush_count; i++)
    if (!A.doc.level.brushes[i].hidden && ed_visible(&A.doc, A.doc.level.brushes[i].id))
      draw_brush(&A.doc.level.brushes[i]);
  glEndList();
  for(int pass=0;pass<2;pass++) {
    glNewList(A.lists+1+(GLuint)pass,GL_COMPILE);glBegin(GL_QUADS);
    for(int i=0;i<A.doc.level.surface_count;i++) {
      const LevelSurface *s=&A.doc.level.surfaces[i];if((s->direction==7)!=(pass==1))continue;
      for(int j=0;j<4;j++) {
        const LevelVertex *v=&s->v[j];
        glColor4f(v->color[0]*0.8f,v->color[1]*0.8f,v->color[2]*0.8f,v->color[3]);glTexCoord2fv(v->uv);glVertex3fv(v->pos);
      }
    }
    glEnd();glEndList();
  }
  lighting_build_preview();
  A.dirty_geometry=false;
}
static void setup_view(const EdView *v)
{
  glViewport(v->x,A.canvas_h-v->y-v->height,v->width,v->height);
  glScissor(v->x,A.canvas_h-v->y-v->height,v->width,v->height);glEnable(GL_SCISSOR_TEST);
  if(v->type==ED_PERSPECTIVE) glClearColor(0.16f,0.185f,0.22f,1);else glClearColor(0.092f,0.111f,0.138f,1);
  glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  glMatrixMode(GL_PROJECTION);glLoadIdentity();
  float aspect=(float)v->width/(float)v->height;
  if(v->type==ED_PERSPECTIVE) {double n=0.08,hh=n*tan(0.5);glFrustum(-hh*aspect,hh*aspect,-hh,hh,n,32768);}
  else glOrtho(-v->half_height*aspect,v->half_height*aspect,-v->half_height,v->half_height,-32768,32768);
  glMatrixMode(GL_MODELVIEW);glLoadIdentity();
  float r[3],u[3],f[3];ev_basis(v,r,u,f);const float *p=v->type==ED_PERSPECTIVE?v->eye:v->center;
  float m[16]={r[0],u[0],-f[0],0,r[1],u[1],-f[1],0,r[2],u[2],-f[2],0,
    -(r[0]*p[0]+r[1]*p[1]+r[2]*p[2]),-(u[0]*p[0]+u[1]*p[1]+u[2]*p[2]),f[0]*p[0]+f[1]*p[1]+f[2]*p[2],1};
  glLoadMatrixf(m);
}
static void draw_grid(const EdView *v)
{
  if(!A.show_grid)return;
  float spacing=A.doc.grid,r[3],u[3],f[3],c[3];ev_basis(v,r,u,f);
  float span=v->type==ED_PERSPECTIVE?48:v->half_height*2.2f;
  while(span/spacing>90)spacing*=2;
  if(v->type==ED_PERSPECTIVE) {
    r[0]=1;r[1]=r[2]=0;u[0]=u[1]=0;u[2]=1;
    c[0]=roundf(v->eye[0]/spacing)*spacing;c[1]=A.work_y+0.008f;c[2]=roundf(v->eye[2]/spacing)*spacing;
  } else for(int k=0;k<3;k++)c[k]=v->center[k];
  float cr=c[0]*r[0]+c[1]*r[1]+c[2]*r[2],cu=c[0]*u[0]+c[1]*u[1]+c[2]*u[2];
  int start=(int)floorf((cr-span)/spacing),end=(int)ceilf((cr+span)/spacing);
  glBegin(GL_LINES);
  for(int i=start;i<=end;i++) {
    float t=(float)i*spacing-cr;bool major=i%8==0;
    glColor3f(major?0.22f:0.15f,major?0.26f:0.18f,major?0.31f:0.225f);
    for(int j=-1;j<=1;j+=2) glVertex3f(c[0]+r[0]*t+u[0]*span*j,c[1]+r[1]*t+u[1]*span*j,c[2]+r[2]*t+u[2]*span*j);
  }
  start=(int)floorf((cu-span)/spacing);end=(int)ceilf((cu+span)/spacing);
  for(int i=start;i<=end;i++) {
    float t=(float)i*spacing-cu;bool major=i%8==0;
    glColor3f(major?0.22f:0.15f,major?0.26f:0.18f,major?0.31f:0.225f);
    for(int j=-1;j<=1;j+=2)glVertex3f(c[0]+u[0]*t+r[0]*span*j,c[1]+u[1]*t+r[1]*span*j,c[2]+u[2]*t+r[2]*span*j);
  }
  glEnd();
}
static void entity_color(const LevelEntity *e)
{
  switch(e->type) {
    case LE_SPAWN:gl_color(0.45f,0.9f,0.67f);break;
    case LE_SUN:case LE_LIGHT:gl_color(1,0.82f,0.36f);break;
    case LE_GOAL:gl_color(0.4f,0.85f,1);break;
    case LE_WAYPOINT:gl_color(0.71f,0.58f,0.95f);break;
    case LE_PICKUP:gl_color(0.95f,0.5f,0.34f);break;
    default:gl_color(0.45f,0.76f,0.9f);break;
  }
}
static void draw_entities(const EdView *v)
{
  glDisable(GL_DEPTH_TEST);glLineWidth(1.4f);
  for(int i=0;i<A.doc.level.entity_count;i++) {
    const LevelEntity *e = &A.doc.level.entities[i];
    if (!ed_visible(&A.doc, e->id))
      continue;
    bool selected = ed_selected(&A.doc, e->id);
    entity_color(e);if(selected)gl_color(1,0.74f,0.27f);
    float size=v->type==ED_PERSPECTIVE?0.3f:fmaxf(0.2f,v->half_height*0.018f);
    glBegin(GL_LINES);
    for(int k=0;k<3;k++)for(int j=-1;j<=1;j+=2) {
      float p[3]={e->pos[0],e->pos[1],e->pos[2]};p[k]+=size*j;glVertex3fv(e->pos);glVertex3fv(p);
    }
    glEnd();
    float lo[3],hi[3];for(int k=0;k<3;k++){lo[k]=e->pos[k]-size*0.65f;hi[k]=e->pos[k]+size*0.65f;}
    gl_box(lo,hi);
    if(e->type==LE_SUN) lighting_arrow(e);
    if(e->type==LE_SPAWN||e->type==LE_CHECKPOINT) {
      glBegin(GL_LINES);glVertex3fv(e->pos);glVertex3f(e->pos[0]+sinf(e->yaw)*1.6f,e->pos[1],e->pos[2]-cosf(e->yaw)*1.6f);glEnd();
    }
    if(selected&&e->type==LE_LIGHT)for(int plane=0;plane<3;plane++) {
      glBegin(GL_LINE_LOOP);for(int n=0;n<64;n++) {
        float p[3]={e->pos[0],e->pos[1],e->pos[2]},ang=(float)n*6.2831853f/64;
        p[(plane+1)%3]+=cosf(ang)*e->radius;p[(plane+2)%3]+=sinf(ang)*e->radius;glVertex3fv(p);
      }glEnd();
    }
  }
  glLineWidth(1);
}
static float gizmo_length(const EdView *v,const float c[3])
{
  if(v->type!=ED_PERSPECTIVE)return v->half_height*0.25f;
  float d=hypotf(hypotf(c[0]-v->eye[0],c[1]-v->eye[1]),c[2]-v->eye[2]);return fmaxf(0.5f,d*0.13f);
}
static void draw_selection(const EdView *v)
{
  if(!A.doc.selected_count)return;
  glDisable(GL_DEPTH_TEST);glLineWidth(2);gl_color(1,0.72f,0.24f);
  for(int i=0;i<A.doc.level.brush_count;i++) {
    const LevelBrush *b=&A.doc.level.brushes[i];if(ed_selected(&A.doc,b->id))wire_brush(b);
  }
  float lo[3],hi[3],c[3];ed_bounds(&A.doc,true,lo,hi);for(int k=0;k<3;k++)c[k]=(lo[k]+hi[k])*0.5f;
  glLineWidth(1);gl_box(lo,hi);
  if (A.tool != TOOL_MOVE && A.tool != TOOL_SCALE)
    return;
  float len=gizmo_length(v,c);
  for(int k=0;k<3;k++) {
    glColor3f(k==0?1:0.3f,k==1?0.94f:0.35f,k==2?1:0.35f);
    glLineWidth(3);float p[3]={c[0],c[1],c[2]};p[k]+=len;
    glBegin(GL_LINES);glVertex3fv(c);glVertex3fv(p);glEnd();
    glPointSize(A.tool==TOOL_SCALE?9:6);glBegin(GL_POINTS);glVertex3fv(p);glEnd();
  }
  glLineWidth(1);glPointSize(1);
}
static void gl_rect(float x,float y,float w,float h,float r,float g,float b)
{
  glColor3f(r,g,b);glBegin(GL_QUADS);glVertex2f(x,y);glVertex2f(x+w,y);glVertex2f(x+w,y+h);glVertex2f(x,y+h);glEnd();
}
static void gl_text(float x,float y,const char *s,float r,float g,float b)
{
  glColor3f(r,g,b);glRasterPos2f(x,y);glListBase(A.font_list-32);glCallLists((GLsizei)strlen(s),GL_UNSIGNED_BYTE,s);
}
static void overlay_2d(void)
{
  glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_TEXTURE_2D);glDisable(GL_CLIP_PLANE0);
  glViewport(0,0,A.canvas_w,A.canvas_h);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,A.canvas_w,A.canvas_h,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
  for(int i=0;i<4;i++) {
    EdView *v=&A.views[i];if(v->width<=0)continue;
    gl_rect((float)v->x-1,(float)v->y-HEADER,(float)v->width+2,HEADER,0.13f,0.154f,0.187f);
    const char *labels[]={"PERSPECTIVE","TOP  X / Z","FRONT  X / Y","SIDE  Z / Y"};
    gl_text((float)v->x+10,(float)v->y-9,labels[i],i==A.active?0.96f:0.65f,i==A.active?0.74f:0.71f,i==A.active?0.34f:0.79f);
    char info[80];if(i)snprintf(info,sizeof info,"%.3g m grid",(double)A.doc.grid);
    if (!i) {
      if (A.cutaway)
        snprintf(info, sizeof info, "CUTAWAY Y > %.2fm", (double)A.work_y + 3.2);
      else
        snprintf(info, sizeof info, "%s", A.textured ? "TEXTURED" : "SHADED");
    }
    gl_text((float)(v->x+v->width-190),(float)v->y-9,info,0.47f,0.54f,0.63f);
    if(i==A.active) {
      glColor3f(0.72f,0.53f,0.24f);glBegin(GL_LINE_LOOP);glVertex2i(v->x,v->y-HEADER);glVertex2i(v->x+v->width,v->y-HEADER);glVertex2i(v->x+v->width,v->y+v->height);glVertex2i(v->x,v->y+v->height);glEnd();
    }
    if(A.tool==TOOL_SCALE&&i&&A.doc.selected_count) {
      float lo[3],hi[3];ed_bounds(&A.doc,true,lo,hi);
      for(int j=0;j<8;j++) {
        float p[3],sx,sy;for(int k=0;k<3;k++)p[k]=(j>>k&1)?hi[k]:lo[k];
        if(ev_project(v,p,&sx,&sy,NULL)&&sx>=v->x&&sx<v->x+v->width&&sy>=v->y&&sy<v->y+v->height) {
          gl_rect(sx-4,sy-4,8,8,0.95f,0.72f,0.28f);gl_rect(sx-2,sy-2,4,4,0.1f,0.12f,0.15f);
        }
      }
    }
  }
  if(A.drag.mode==DRAG_MARQUEE) {
    glColor3f(0.95f,0.75f,0.34f);glBegin(GL_LINE_LOOP);
    glVertex2i(A.drag.start_x,A.drag.start_y);glVertex2i(A.drag.last_x,A.drag.start_y);glVertex2i(A.drag.last_x,A.drag.last_y);glVertex2i(A.drag.start_x,A.drag.last_y);glEnd();
  }
}
static void preview_sky(const EdView *v)
{
  if(!A.sky_preview || !A.textured)return;
  glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,A.atlas[2]);glColor3f(1,1,1);
  glBegin(GL_QUADS);
  for(int y=0;y<20;y++)for(int x=0;x<40;x++)for(int j=0;j<4;j++) {
    float u=(float)(x+(j==1||j==2))/40,t=(float)(y+(j>=2))/20;
    float lon=u*2*(float)M_PI+A.doc.level.sky_yaw,lat=(0.5f-t)*(float)M_PI,r=120;
    glTexCoord2f(u,t);glVertex3f(v->eye[0]+sinf(lon)*cosf(lat)*r,v->eye[1]+sinf(lat)*r,v->eye[2]-cosf(lon)*cosf(lat)*r);
  }
  glEnd();glDisable(GL_TEXTURE_2D);glDepthMask(GL_TRUE);
}
static void displacement_handles(const EdView *v)
{
  if(A.tool!=TOOL_SCULPT)return;
  glDisable(GL_DEPTH_TEST);glPointSize(6);glColor3f(1,0.75f,0.25f);glBegin(GL_POINTS);
  for(int i=0;i<A.doc.selected_count;i++) {
    const LevelBrush *b=ed_brush(&A.doc,A.doc.selected[i]);if(!b || b->shape!=LS_DISPLACEMENT)continue;
    const LevelDisplacement *d=level_displacement_const(&A.doc.level,b->id);if(!d)continue;int m=1<<d->power;
    for(int z=0;z<=m;z++)for(int x=0;x<=m;x++) {
      float xx=b->min[0]+(b->max[0]-b->min[0])*(float)x/m,zz=b->min[2]+(b->max[2]-b->min[2])*(float)z/m;
      bool affected = A.radius_brush && A.sculpt_hit &&
                      hypotf(xx - A.sculpt_position[0], zz - A.sculpt_position[2]) <= A.brush_radius;
      glColor3f(affected ? 0.45f : 1, affected ? 1 : 0.75f, affected ? 0.7f : 0.25f);
      glVertex3f(xx,geo_top(b->min,b->max,b->shape,d,xx,zz,NULL)+0.015f,zz);
    }
  }
  glEnd();glPointSize(1);(void)v;
}
static void render(void)
{
  if(lighting_busy() || !A.rc||!A.ready||!A.dirty_gl)return;
  wglMakeCurrent(A.dc,A.rc);
  if(A.dirty_geometry)rebuild_geometry();
  glDisable(GL_SCISSOR_TEST);glClearColor(0.05f,0.06f,0.08f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  for(int i=0;i<4;i++) {
    const EdView *v=&A.views[i];if(v->width<=0||v->height<=0)continue;setup_view(v);
    glDisable(GL_BLEND);glDisable(GL_TEXTURE_2D);glDisable(GL_CLIP_PLANE0);
    if(!i) {
      preview_sky(v);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
      if(A.cutaway){GLdouble plane[4]={0,-1,0,(GLdouble)A.work_y+3.2};glClipPlane(GL_CLIP_PLANE0,plane);glEnable(GL_CLIP_PLANE0);}
      if(A.textured)glEnable(GL_TEXTURE_2D);
      if (A.light_usable && A.preview_lighting) lighting_draw_preview();
      else {
      glBindTexture(GL_TEXTURE_2D,A.atlas[0]);glCallList(A.lists);
      if (A.show_details && (A.doc.visible_groups & 1)) {
        glCallList(A.lists+1);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
        glBindTexture(GL_TEXTURE_2D,A.atlas[1]);glCallList(A.lists+2);glDepthMask(GL_TRUE);glDisable(GL_BLEND);
      }
      }
      glDisable(GL_TEXTURE_2D);glDisable(GL_CLIP_PLANE0);draw_grid(v);
      if (A.show_colliders) {
        gl_color(0.4f, 0.6f, 0.9f);
        for (int b = 0; b < A.doc.level.brush_count; b++)
          if (A.doc.level.brushes[b].hidden && ed_visible(&A.doc, A.doc.level.brushes[b].id))
            wire_brush(&A.doc.level.brushes[b]);
      }
    } else {
      glDisable(GL_DEPTH_TEST);draw_grid(v);gl_color(0.35f,0.47f,0.59f);
      glBegin(GL_LINES);glEnd();
      for(int b=0;b<A.doc.level.brush_count;b++) {
        const LevelBrush *box = &A.doc.level.brushes[b];
        if (!ed_visible(&A.doc, box->id))
          continue;
        if (box->hidden && !A.show_colliders)
          continue;
        if(box->kind==LB_BOARDS)gl_color(0.65f,0.41f,0.29f);else if(box->hidden)gl_color(0.3f,0.38f,0.52f);else gl_color(0.34f,0.46f,0.57f);
        wire_brush(box);
      }
    }
    draw_entities(v);
    draw_selection(v);
    displacement_handles(v);
    advanced_draw(v);
    if(A.drag.mode==DRAG_CREATE){gl_color(1,0.85f,0.4f);glLineWidth(2);gl_box(A.drag.preview_lo,A.drag.preview_hi);glLineWidth(1);}
  }
  overlay_2d();glFlush();SwapBuffers(A.dc);A.dirty_gl=false;
}
static void upload_preview_textures(void)
{
  if(!A.rc)return;
  wglMakeCurrent(A.dc,A.rc);
  unsigned char *pixels=malloc(GAME_ATLAS_SIZE*GAME_ATLAS_SIZE*4u);if(!pixels)return;
  for(int pass=0;pass<3;pass++) {
    const uint32_t *src=pass==2?game_sky_pixels():atlas_px;
    if(!src)continue;
    int w=pass==2?ASSET_SKY_W:GAME_ATLAS_SIZE,h=pass==2?ASSET_SKY_H:GAME_ATLAS_SIZE;
    for(int i=0;i<w*h;i++){uint32_t c=src[i];pixels[i*4]=(unsigned char)(c>>16);pixels[i*4+1]=(unsigned char)(c>>8);pixels[i*4+2]=(unsigned char)c;pixels[i*4+3]=pass==1?(unsigned char)(c>>24):255;}
    glBindTexture(GL_TEXTURE_2D,A.atlas[pass]);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,pass==2?GL_LINEAR:GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,pass==2?GL_LINEAR:GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,pass==2?GL_REPEAT:GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
  }
  free(pixels);A.sky_preview=game_sky_pixels()!=NULL;A.dirty_gl=true;
}
static void reload_assets(void)
{
  if(!A.ready || !A.rc)return;
  const Level *l=&A.doc.level;
  if(A.assets_loaded && A.loaded_texture_count==l->texture_count && !memcmp(A.loaded_textures,l->textures,sizeof l->textures) &&
     !strcmp(A.loaded_sky,l->sky) && A.loaded_sky_yaw==l->sky_yaw && !wcscmp(A.loaded_asset_map,A.path))return;
  char map[131072],message[512]="Map path is too long in UTF-8";AssetSet *set=NULL;
  bool ok=wide_to_utf8(A.path[0]?A.path:L"untitled.pmap",map,sizeof map) && assets_prepare(l,map,&set,message,sizeof message);
  if(ok){assets_commit(set);upload_preview_textures();}
  else {error_message(message);}
  A.loaded_texture_count=l->texture_count;memcpy(A.loaded_textures,l->textures,sizeof l->textures);
  strcpy(A.loaded_sky,l->sky);A.loaded_sky_yaw=l->sky_yaw;wcscpy(A.loaded_asset_map,A.path);A.assets_loaded=true;
}
static bool init_gl(void)
{
  A.dc=GetDC(A.canvas);
  PIXELFORMATDESCRIPTOR p={0};p.nSize=sizeof p;p.nVersion=1;p.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;p.iPixelType=PFD_TYPE_RGBA;p.cColorBits=24;p.cDepthBits=24;p.iLayerType=PFD_MAIN_PLANE;
  int format=ChoosePixelFormat(A.dc,&p);if(!format||!SetPixelFormat(A.dc,format,&p))return false;
  A.rc=wglCreateContext(A.dc);if(!A.rc||!wglMakeCurrent(A.dc,A.rc))return false;
  glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glShadeModel(GL_FLAT);
  glGenTextures(3,A.atlas);atlas_paint();upload_preview_textures();
  glGenTextures(1, &A.light_texture);
  A.lists=glGenLists(6);A.font_list=glGenLists(96);
  HGDIOBJ old=SelectObject(A.dc,A.font);wglUseFontBitmapsW(A.dc,32,96,A.font_list);SelectObject(A.dc,old);
  A.dirty_geometry=A.dirty_gl=true;
  fprintf(stderr,"EDITOR READY: OpenGL %s; Xbox backend remains XSDK\n",(const char *)glGetString(GL_VERSION));fflush(stderr);
  return true;
}

/* -------------------------- Documents and commands --------------------- */
static bool validate_document(bool announce)
{
  LevelError e;
  if(!level_validate(&A.doc.level,&e)){level_error(&e);return false;}
  char asset_map[131072],asset_message[512];AssetSet *asset_set=NULL;
  if(!wide_to_utf8(A.path[0]?A.path:L"untitled.pmap",asset_map,sizeof asset_map)){error_message("Map path too long in UTF-8");return false;}
  if(!assets_prepare(&A.doc.level,asset_map,&asset_set,asset_message,sizeof asset_message)){error_message(asset_message);return false;}
  assets_discard(asset_set);
  set_message(L"Validating with the shared engine mesher and collision grid...");UpdateWindow(A.window);
  HCURSOR old=SetCursor(LoadCursorW(NULL,IDC_WAIT));
  bool ok=world_build_level(&A.doc.level);SetCursor(old);
  if(!ok) {
    error_message("Engine budget exceeded. Limit: 60000 static quads, 1200 cell ranges, 8000 moving train vertices. Reduce brush size/subdivisions or split the level.");
    return false;
  }
  GameMesh mesh;game_world_mesh(&mesh);
  A.light_current = lighting_current(&A.doc.level) && game_lightmap_pixels(NULL, NULL) != NULL;
  const char *light_state = lighting_current(&A.doc.level) && !A.light_current
                              ? "MESH MISMATCH / REBAKE REQUIRED" : lighting_state(&A.doc.level);
  wchar_t msg[512];swprintf(msg,512,L"VALID: %d brushes, %d entities, %u quads. Lighting: %hs. Schema/grid/mesh budgets passed.",A.doc.level.brush_count,A.doc.level.entity_count,mesh.index_count/6,light_state);
  set_message(msg);
  if(announce) modal_message(A.window,msg,L"PANELKA - level validation",MB_OK|MB_ICONINFORMATION);
  return true;
}
static bool save_document(bool choose)
{
  if(lighting_busy() || A.drag.mode!=DRAG_NONE)return false;
  if(!validate_document(false))return false;
  wchar_t path[32768];wcsncpy(path,A.path,32767);path[32767]=0;
  if(choose||!path[0]) {
    if(!path[0])wcscpy(path,L"level.pmap");
    OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=A.window;
    of.lpstrFilter=L"PANELKA maps (*.pmap)\0*.pmap\0All files\0*.*\0";
    of.lpstrFile=path;of.nMaxFile=32768;of.lpstrDefExt=L"pmap";
    of.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
    BOOL chosen=GetSaveFileNameW(&of);wake_viewport();if(!chosen)return false;
  }
  if(wcslen(path)+5>=32768){error_message("File path too long");return false;}
  char asset_message[512];
  if(!ew_copy_assets(&A.doc.level,A.path,path,asset_message,sizeof asset_message)){error_message(asset_message);return false;}
  wchar_t temp[32768],backup[32768];wcscpy(temp,path);wcscat(temp,L".tmp");wcscpy(backup,path);wcscat(backup,L".bak");
  char utf[32768];if(!wide_to_utf8(temp,utf,sizeof utf)){error_message("File path is too long in UTF-8");return false;}
  LevelError e;
  if(!level_save(utf,&A.doc.level,&e)){DeleteFileW(temp);level_error(&e);return false;}
  bool exists=GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES;
  BOOL ok=exists?ReplaceFileW(path,temp,backup,REPLACEFILE_IGNORE_MERGE_ERRORS,NULL,NULL):MoveFileExW(temp,path,MOVEFILE_WRITE_THROUGH);
  if(!ok) {
    DWORD error=GetLastError();DeleteFileW(temp);
    wchar_t b[256];swprintf(b,256,L"Atomic save failed (Windows error %lu). The original file has not been intentionally overwritten.",(unsigned long)error);
    modal_message(A.window,b,L"PANELKA - save failed",MB_OK|MB_ICONERROR);return false;
  }
  wcscpy(A.path,path);ed_mark_saved(&A.doc);update_title();
  set_message(L"Saved map + inline bake (PMAP 4 for Sun / PMAP 3 otherwise). F6 installs this map and its assets beside the XEX. Choose it in the game with "
              L"START. A .bak keeps the previous save.");
  fprintf(stderr,"EDITOR SAVED: %ls\n",path);fflush(stderr);SetFocus(A.canvas);return true;
}
static bool confirm_discard(void)
{
  if(!ed_dirty(&A.doc))return true;
  int answer=modal_message(A.window,L"Save changes before continuing?",L"PANELKA - unsaved level",MB_YESNOCANCEL|MB_ICONQUESTION);
  if(answer==IDCANCEL)return false;
  return answer==IDNO||save_document(false);
}
static void initial_camera(void)
{
  float spawn[3]={0,0,0};
  for(int i=0;i<A.doc.level.entity_count;i++)if(A.doc.level.entities[i].type==LE_SPAWN)memcpy(spawn,A.doc.level.entities[i].pos,sizeof spawn);
  for(int i=0;i<4;i++) {
    EdView *v=&A.views[i];v->type=i;v->half_height=16;
    memcpy(v->center,spawn,sizeof spawn);v->center[1]+=1.5f;
    v->yaw=-0.68f;v->pitch=-0.43f;
    v->eye[0]=spawn[0]+18;v->eye[1]=spawn[1]+14;v->eye[2]=spawn[2]+20;
  }
  if(A.doc.level.brush_count<200) {
    float lo[3],hi[3];ed_bounds(&A.doc,false,lo,hi);
    A.views[0].yaw=-0.62f;A.views[0].pitch=-0.62f;
    ev_frame(&A.views[0],lo,hi);ev_frame(&A.views[1],lo,hi);
    A.views[2].center[1]=2;A.views[2].half_height=9;
    A.views[3].center[1]=2;A.views[3].center[2]=0;A.views[3].half_height=23;
  }
  A.work_y = spawn[1];
  A.active = 0;
  A.maximized = -1;
  A.tool = TOOL_MOVE;
  A.category = 0;
  A.face_id = A.vertex_id = 0;
  A.face_index = -1;
  A.clip_ready = A.sculpt_hit = false;
  layout_views();
}
static bool open_path(const wchar_t *path)
{
  char utf[131072];wchar_t full[32768];
  if(!wide_to_utf8(path,utf,sizeof utf)){error_message("Map path too long in UTF-8");return false;}
  DWORD n=GetFullPathNameW(path,32768,full,NULL);
  if(!n || n>=32768){error_message("Cannot resolve map path");return false;}
  Level incoming;level_init(&incoming);LevelError e;
  if(!level_load(utf,&incoming,&e)){level_error(&e);level_free(&incoming);return false;}
  AssetSet *set=NULL;char message[512];
  if(!assets_prepare(&incoming,utf,&set,message,sizeof message)){level_free(&incoming);error_message(message);return false;}
  /* The live document/history and preview are untouched until ALL dependencies
   * are readable. A failed Open must not silently show the old map's textures. */
  ed_clear_history(&A.doc);level_free(&A.doc.level);A.doc.level=incoming;
  A.doc.selected_count=0;A.doc.revision=A.doc.next_revision++;ed_mark_saved(&A.doc);
  wcscpy(A.path,full);assets_commit(set);upload_preview_textures();
  A.loaded_texture_count=A.doc.level.texture_count;memcpy(A.loaded_textures,A.doc.level.textures,sizeof A.loaded_textures);
  strcpy(A.loaded_sky,A.doc.level.sky);A.loaded_sky_yaw=A.doc.level.sky_yaw;wcscpy(A.loaded_asset_map,A.path);A.assets_loaded=true;
  initial_camera();changed(true);
  set_message(L"Map loaded. F frames the selection; Home frames the full map. The Xbox game reads PMAP 1, 2 "
              L"3 and 4, including Sun / inline lightmaps, geometry and asset references.");
  return true;
}
static void open_dialog(void)
{
  if(!confirm_discard())return;
  wchar_t path[32768]=L"";OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=A.window;
  of.lpstrFilter=L"PANELKA maps (*.pmap)\0*.pmap\0All files\0*.*\0";of.lpstrFile=path;of.nMaxFile=32768;
  of.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  BOOL chosen=GetOpenFileNameW(&of);wake_viewport();
  if(chosen){open_path(path);SetFocus(A.canvas);}
}
static void apply_properties(void)
{
  if (lighting_busy() || lighting_apply()) return;
  if (advanced_apply())
    return;
  if(!A.doc.selected_count)return;
  float p[3],size[3],color[3],pa=0,pb=0;
  for(int k=0;k<3;k++)if(!get_num(P_X+k,&p[k])||!get_num(P_W+k,&size[k])||!get_num(P_R+k,&color[k])) {
    error_message("Enter finite decimal numbers, using a dot as the decimal separator.");return;
  }
  if(!get_num(P_A,&pa)||!get_num(P_BPARAM,&pb)){error_message("Invalid numeric parameter");return;}
  uint32_t id=selected_id();LevelBrush *b=ed_brush(&A.doc,id);LevelEntity *e=ed_entity(&A.doc,id);
  if(!ed_begin(&A.doc)){error_message("Not enough memory for undo");return;}
  if(!e) {
    for(int k=0;k<3;k++)if(size[k]<0.025f){ed_cancel(&A.doc);error_message("Brush dimensions must be at least 0.025 metres");return;}
    float lo[3],hi[3],old_lo[3],old_hi[3];bool transform=false;
    ed_bounds(&A.doc,true,old_lo,old_hi);
    for(int k=0;k<3;k++) {
      lo[k]=p[k]-size[k]*0.5f;hi[k]=p[k]+size[k]*0.5f;
      if(p[k]!=(old_lo[k]+old_hi[k])*0.5f||size[k]!=old_hi[k]-old_lo[k])transform=true;
    }
    if(transform)ed_resize(&A.doc,lo,hi);
  } else memcpy(e->pos,p,sizeof p);
  wchar_t w[512];char utf[2048];GetWindowTextW(A.prop[P_NAME],w,512);
  if(!wide_to_utf8(w,utf,sizeof utf)||strlen(utf)>=LEVEL_NAME_SIZE){ed_cancel(&A.doc);error_message("Object name is limited to 63 UTF-8 bytes");return;}
  if(b) {
    strcpy(b->name,utf);memcpy(b->tint,color,sizeof color);
    if(pa<1||pa>4||fabsf(pa-roundf(pa))>0.001f||pb<0||pb>255||fabsf(pb-roundf(pb))>0.001f){ed_cancel(&A.doc);error_message("Subdivision is an integer 1..4; face mask is an integer 0..255");return;}
    b->fine=(uint8_t)pa;b->skip=(uint8_t)pb;
    b->solid=(uint8_t)(SendMessageW(A.prop[P_C1],BM_GETCHECK,0,0)==BST_CHECKED);
    b->hidden=(uint8_t)(SendMessageW(A.prop[P_C2],BM_GETCHECK,0,0)==BST_CHECKED);
  }
  if(e) {
    strcpy(e->name,utf);
    switch(e->type) {
      case LE_SPAWN:case LE_CHECKPOINT:e->yaw=pa*(float)M_PI/180;break;
      case LE_LIGHT:
        memcpy(e->color,color,sizeof color);e->radius=pa;e->shaft_y=pb;
        e->shaft=SendMessageW(A.prop[P_C1],BM_GETCHECK,0,0)==BST_CHECKED;e->flicker=SendMessageW(A.prop[P_C2],BM_GETCHECK,0,0)==BST_CHECKED;break;
      case LE_PICKUP:case LE_WAYPOINT:case LE_GOAL:
        if(pa<0||pa>128||fabsf(pa-roundf(pa))>0.001f){ed_cancel(&A.doc);error_message("Entity parameter must be an integer");return;}
        if(e->type==LE_PICKUP)e->item=(int)pa;else if(e->type==LE_GOAL)e->mode=(int)pa;else e->leg=(int)pa;
        if(e->type==LE_WAYPOINT) {
          GetWindowTextW(A.prop[P_HINT],w,512);
          if(!wide_to_utf8(w,utf,sizeof utf)||strlen(utf)>=sizeof e->text){ed_cancel(&A.doc);error_message("Waypoint hint is limited to 191 UTF-8 bytes");return;}
          strcpy(e->text,utf);
        }
        break;
      default:break;
    }
  }
  int mat=(int)SendMessageW(A.prop[P_MATERIAL],CB_GETCURSEL,0,0),kind=(int)SendMessageW(A.prop[P_KIND],CB_GETCURSEL,0,0);
  for(int i=0;i<A.doc.level.brush_count;i++) {
    LevelBrush *o=&A.doc.level.brushes[i];if(!ed_selected(&A.doc,o->id))continue;
    if(mat>0&&mat!=A.material_initial) {
      int value=(int)SendMessageW(A.prop[P_MATERIAL],CB_GETITEMDATA,(WPARAM)mat,0);
      if (level_material_valid(value)) {
        for (int k = 0; k < 6; k++)
          o->tex[k] = (uint16_t)value;
        LevelConvex *poly = level_convex(&A.doc.level, o->id);
        if (poly)
          for (int f = 0; f < poly->face_count; f++)
            poly->face[f].material = (uint16_t)value;
      }
    }
    if(kind>=0&&kind<8&&kind!=A.kind_initial) {
      if (kind == 7 && o->shape == LS_CONVEX) {
        ed_cancel(&A.doc);
        error_message("Convex solids cannot become heightfields. Convert to a box/ramp explicitly first.");
        return;
      }
      if(kind==7 && o->shape!=LS_DISPLACEMENT) {
        LevelDisplacement *grid=level_add_displacement(&A.doc.level,o->id,2);
        if(!grid){ed_cancel(&A.doc);error_message("Displacement grid limit or memory exhausted");return;}
        for(int z=0;z<=4;z++)for(int x=0;x<=4;x++) {
          float xx=o->min[0]+(o->max[0]-o->min[0])*(float)x/4,zz=o->min[2]+(o->max[2]-o->min[2])*(float)z/4;
          float h=(geo_top(o->min,o->max,o->shape,NULL,xx,zz,NULL)-o->min[1])/(o->max[1]-o->min[1]);
          grid->height[z*LEVEL_DISP_STRIDE+x]=fmaxf(0.000001f,h);
        }
      }
      o->kind=(uint8_t)(kind<3?kind:LB_SOLID);o->shape=(uint8_t)(kind==7?LS_DISPLACEMENT:kind>=3?kind-2:LS_BOX);
    }
  }
  int kept_grids=0;
  for(int i=0;i<A.doc.level.displacement_count;i++) {
    LevelDisplacement *grid=&A.doc.level.displacements[i];const LevelBrush *owner=ed_brush(&A.doc,grid->brush_id);
    if(owner && owner->shape==LS_DISPLACEMENT)A.doc.level.displacements[kept_grids++]=*grid;
  }
  A.doc.level.displacement_count=kept_grids;
  int kept_poly = 0;
  for (int i = 0; i < A.doc.level.convex_count; i++) {
    LevelConvex *poly = &A.doc.level.convex[i];
    const LevelBrush *owner = ed_brush(&A.doc, poly->brush_id);
    if (owner && owner->shape == LS_CONVEX)
      A.doc.level.convex[kept_poly++] = *poly;
  }
  A.doc.level.convex_count = kept_poly;
  LevelError err;if(!level_validate(&A.doc.level,&err)){ed_cancel(&A.doc);level_error(&err);return;}
  ed_commit(&A.doc);changed(true);SetFocus(A.canvas);set_message(L"Properties applied. One undo step; per-face materials are preserved unless changed explicitly.");
}

static LRESULT CALLBACK edit_shortcuts(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data)
{
  (void)id;(void)data;
  if(msg==WM_KEYDOWN&&wp=='A'&&ctrl()){SendMessageW(h,EM_SETSEL,0,-1);return 0;}
  if(msg==WM_CHAR&&wp==1)return 0;
  return DefSubclassProc(h,msg,wp,lp);
}

static struct {HWND window,field[4],check;bool done;} Settings;
static LRESULT CALLBACK settings_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
  if(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL)) {
    if(LOWORD(wp)==IDOK) {
      wchar_t w[512];char name[256],objective[1024],number_a[128],number_b[128];float fog,kill;
      GetWindowTextW(Settings.field[0],w,512);bool name_ok=wide_to_utf8(w,name,sizeof name);
      GetWindowTextW(Settings.field[1],w,512);bool objective_ok=wide_to_utf8(w,objective,sizeof objective);
      GetWindowTextW(Settings.field[2],w,512);wide_to_utf8(w,number_a,sizeof number_a);
      GetWindowTextW(Settings.field[3],w,512);wide_to_utf8(w,number_b,sizeof number_b);
      if(!name_ok||!objective_ok||strlen(name)>=LEVEL_NAME_SIZE||strlen(objective)>=LEVEL_TEXT_SIZE||!level_parse_float(number_a,&fog)||!level_parse_float(number_b,&kill)) {
        modal_message(h,L"Use a name up to 63 UTF-8 bytes, objective up to 191 bytes, and finite decimal numbers.",L"Invalid level properties",MB_OK|MB_ICONWARNING);return 0;
      }
      if(!ed_begin(&A.doc))return 0;
      strcpy(A.doc.level.name,name);strcpy(A.doc.level.objective,objective);A.doc.level.fog_density=fog;A.doc.level.kill_y=kill;
      A.doc.level.legacy_objectives=SendMessageW(Settings.check,BM_GETCHECK,0,0)==BST_CHECKED;
      LevelError e;if(!level_validate(&A.doc.level,&e)){ed_cancel(&A.doc);level_error(&e);return 0;}
      ed_commit(&A.doc);changed(false);
    }
    DestroyWindow(h);return 0;
  }
  if(msg==WM_CLOSE){DestroyWindow(h);return 0;}
  if(msg==WM_DESTROY){Settings.done=true;return 0;}
  return DefWindowProcW(h,msg,wp,lp);
}
static void level_settings(void)
{
  WNDCLASSW wc={0};wc.lpfnWndProc=settings_proc;wc.hInstance=A.instance;wc.lpszClassName=L"PanelkaSettings";wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&wc);
  RECT parent;GetWindowRect(A.window,&parent);Settings.done=false;
  HWND h=CreateWindowExW(WS_EX_DLGMODALFRAME,wc.lpszClassName,L"Level properties",WS_CAPTION|WS_SYSMENU|WS_POPUP,(parent.left+parent.right-520)/2,(parent.top+parent.bottom-350)/2,520,350,A.window,NULL,A.instance,NULL);Settings.window=h;
  const wchar_t *labels[]={L"Level name",L"HUD objective",L"Fog density (0.005 .. 0.5)",L"Kill plane Y (metres)"};
  wchar_t value[512];
  for(int i=0;i<4;i++) {
    HWND label=CreateWindowW(L"STATIC",labels[i],WS_CHILD|WS_VISIBLE,18,18+i*48,225,20,h,NULL,A.instance,NULL);SendMessageW(label,WM_SETFONT,(WPARAM)A.font,0);
    Settings.field[i]=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,244,16+i*48,250,26,h,(HMENU)(INT_PTR)(40+i),A.instance,NULL);SendMessageW(Settings.field[i],WM_SETFONT,(WPARAM)A.font,0);SetWindowSubclass(Settings.field[i],edit_shortcuts,1,0);
    if(i<2)utf8_to_wide(i?A.doc.level.objective:A.doc.level.name,value,512);else swprintf(value,512,L"%.9g",(double)(i==2?A.doc.level.fog_density:A.doc.level.kill_y));
    SetWindowTextW(Settings.field[i],value);
  }
  Settings.check=CreateWindowW(L"BUTTON",L"Original climb objectives and train scenery",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,18,215,470,24,h,NULL,A.instance,NULL);SendMessageW(Settings.check,WM_SETFONT,(WPARAM)A.font,0);SendMessageW(Settings.check,BM_SETCHECK,A.doc.level.legacy_objectives,0);
  HWND ok=CreateWindowW(L"BUTTON",L"Apply",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,280,263,100,30,h,(HMENU)IDOK,A.instance,NULL);SendMessageW(ok,WM_SETFONT,(WPARAM)A.font,0);
  HWND cancel=CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,394,263,100,30,h,(HMENU)IDCANCEL,A.instance,NULL);SendMessageW(cancel,WM_SETFONT,(WPARAM)A.font,0);
  EnableWindow(A.window,FALSE);ShowWindow(h,SW_SHOW);SetFocus(Settings.field[0]);
  MSG m;while(!Settings.done&&GetMessageW(&m,NULL,0,0)>0){if(!IsDialogMessageW(h,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
  EnableWindow(A.window,TRUE);SetForegroundWindow(A.window);SetFocus(A.canvas);wake_viewport();
}
static struct {HWND edit;bool done,accepted;float value;} NumberPrompt;
static LRESULT CALLBACK number_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
  if(msg==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL)) {
    if(LOWORD(wp)==IDOK) {
      wchar_t w[100];char s[256];GetWindowTextW(NumberPrompt.edit,w,100);
      if(!wide_to_utf8(w,s,sizeof s) || !level_parse_float(s,&NumberPrompt.value)) {
        modal_message(h,L"Enter a finite decimal number using a dot.",L"Invalid number",MB_OK|MB_ICONWARNING);return 0;
      }
      NumberPrompt.accepted=true;
    }
    DestroyWindow(h);return 0;
  }
  if(msg==WM_CLOSE){DestroyWindow(h);return 0;}
  if(msg==WM_DESTROY){NumberPrompt.done=true;return 0;}
  return DefWindowProcW(h,msg,wp,lp);
}
static bool ask_number(const wchar_t *title,const wchar_t *label,const wchar_t *help,float initial,float *result)
{
  WNDCLASSW wc={0};wc.lpfnWndProc=number_proc;wc.hInstance=A.instance;wc.lpszClassName=L"PanelkaNumber";wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&wc);
  RECT r;GetWindowRect(A.window,&r);NumberPrompt.done=NumberPrompt.accepted=false;
  HWND h=CreateWindowExW(WS_EX_DLGMODALFRAME,wc.lpszClassName,title,WS_CAPTION|WS_SYSMENU|WS_POPUP,(r.left+r.right-550)/2,(r.top+r.bottom-230)/2,550,230,A.window,NULL,A.instance,NULL);
  HWND t=CreateWindowW(L"STATIC",label,WS_CHILD|WS_VISIBLE,18,18,500,22,h,NULL,A.instance,NULL);SendMessageW(t,WM_SETFONT,(WPARAM)A.font,0);
  NumberPrompt.edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,18,48,205,28,h,NULL,A.instance,NULL);SendMessageW(NumberPrompt.edit,WM_SETFONT,(WPARAM)A.font,0);SetWindowSubclass(NumberPrompt.edit,edit_shortcuts,1,0);
  wchar_t value[64];swprintf(value,64,L"%.7g",(double)initial);SetWindowTextW(NumberPrompt.edit,value);
  t=CreateWindowW(L"STATIC",help,WS_CHILD|WS_VISIBLE,18,87,508,46,h,NULL,A.instance,NULL);SendMessageW(t,WM_SETFONT,(WPARAM)A.font,0);
  HWND ok=CreateWindowW(L"BUTTON",L"Apply",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,308,147,100,30,h,(HMENU)IDOK,A.instance,NULL);SendMessageW(ok,WM_SETFONT,(WPARAM)A.font,0);
  HWND cancel=CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,420,147,100,30,h,(HMENU)IDCANCEL,A.instance,NULL);SendMessageW(cancel,WM_SETFONT,(WPARAM)A.font,0);
  EnableWindow(A.window,FALSE);ShowWindow(h,SW_SHOW);SetFocus(NumberPrompt.edit);SendMessageW(NumberPrompt.edit,EM_SETSEL,0,-1);
  MSG m;while(!NumberPrompt.done&&GetMessageW(&m,NULL,0,0)>0){if(!IsDialogMessageW(h,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
  EnableWindow(A.window,TRUE);SetForegroundWindow(A.window);SetFocus(A.canvas);wake_viewport();
  if(NumberPrompt.accepted)*result=NumberPrompt.value;
  return NumberPrompt.accepted;
}
static void import_image(bool sky)
{
  if(!sky && A.doc.level.texture_count>=LEVEL_MAX_TEXTURES){error_message("A map supports 32 imported world textures. Reuse an existing material.");return;}
  if(!A.path[0] && !save_document(false))return;
  char path[LEVEL_ASSET_PATH],name[LEVEL_NAME_SIZE],message[512];
  bool imported=ew_import_image(A.window,A.path,sky,path,name,message,sizeof message);wake_viewport();
  if(!imported){if(message[0])error_message(message);return;}
  if(!ed_begin(&A.doc)){error_message("Not enough memory for import undo. Prepared asset remains on disk, but the document was not changed.");return;}
  if(sky){strcpy(A.doc.level.sky,path);A.doc.level.sky_yaw=0;}
  else {
    int slot=0;while(slot<LEVEL_MAX_TEXTURES && level_texture(&A.doc.level,LEVEL_TEXTURE_FIRST+slot))slot++;
    if(slot==LEVEL_MAX_TEXTURES){ed_cancel(&A.doc);return;}
    LevelTexture *t=&A.doc.level.textures[A.doc.level.texture_count++];memset(t,0,sizeof *t);
    t->material=(uint16_t)(LEVEL_TEXTURE_FIRST+slot);strcpy(t->name,name);strcpy(t->path,path);
    assign_material(t->material);
    A.paint_material = t->material;
  }
  ed_commit(&A.doc);changed(true);SetFocus(A.canvas);
  set_message(sky?L"Sky imported as a console-ready 1024 x 512 panorama. Level > Sky yaw rotates it. Save / F6 includes the dependency.":L"Texture imported into a dedicated 64 x 64 slot and applied to selected brushes. Available in the material dropdown. Undo never deletes authored asset files.");
  fprintf(stderr,"EDITOR IMPORTED %s: %s\n",sky?"SKY":"TEXTURE",path);fflush(stderr);
}
static bool write_deployed_map(const wchar_t *path)
{
  wchar_t directory[32768],temp[32768],backup[32768];wcscpy(directory,path);
  wchar_t *end=wcsrchr(directory,L'\\');wchar_t *slash=wcsrchr(directory,L'/');if(slash&&(!end||slash>end))end=slash;
  if(end)*(end+1)=0;else wcscpy(directory,L".\\");
  if(wcslen(path)+5>=32768 || !GetTempFileNameW(directory,L"map",0,temp)){error_message("Cannot reserve a temporary file in the deployment directory");return false;}
  char utf[131072];LevelError e;
  if(!wide_to_utf8(temp,utf,sizeof utf)){DeleteFileW(temp);error_message("Deployment path too long in UTF-8");return false;}
  if(!level_save(utf,&A.doc.level,&e)){DeleteFileW(temp);level_error(&e);return false;}
  wcscpy(backup,path);wcscat(backup,L".bak");
  bool exists=GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES;
  BOOL ok=exists?ReplaceFileW(path,temp,backup,REPLACEFILE_IGNORE_MERGE_ERRORS,NULL,NULL):MoveFileExW(temp,path,MOVEFILE_WRITE_THROUGH);
  if(!ok){DeleteFileW(temp);error_message("Atomic deployment failed. Check directory permissions / disk space.");return false;}
  return true;
}
static void deploy_document(void)
{
  if(!save_document(false))return;
  if (lighting_sun(&A.doc.level) && !A.light_current &&
      modal_message(A.window, L"Sun lighting is missing, STALE or its mesh differs. The XEX will use unshadowed lighting, not the old bake.\n\nCancel and run Lighting > Bake, or continue installing this work-in-progress map?",
                    L"PANELKA - rebake recommended", MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONWARNING) != IDOK) return;
  wchar_t target[32768],folder[32768];GetModuleFileNameW(A.instance,folder,32768);wchar_t *end=wcsrchr(folder,L'\\');if(end)*(end+1)=0;
  if(wcslen(folder)+8>=32768)return;
  wcscat(folder,L"levels");CreateDirectoryW(folder,NULL);
  const wchar_t *base=A.path;for(const wchar_t *s=A.path;*s;s++)if(*s=='/'||*s=='\\')base=s+1;
  if(wcslen(folder)+wcslen(base)+2>=32768)return;
  swprintf(target,32768,L"%ls\\%ls",folder,base);
  OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=A.window;of.lpstrTitle=L"Install map + assets: choose the levels folder beside panelka.xex";
  of.lpstrFilter=L"PANELKA maps (*.pmap)\0*.pmap\0";of.lpstrFile=target;of.nMaxFile=32768;of.lpstrDefExt=L"pmap";
  of.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
  BOOL chosen=GetSaveFileNameW(&of);wake_viewport();if(!chosen)return;
  char message[512];
  if(!ew_copy_assets(&A.doc.level,A.path,target,message,sizeof message)){error_message(message);return;}
  if(_wcsicmp(A.path,target) && !write_deployed_map(target))return;
  wchar_t notice[768];swprintf(notice,768,L"Installed: %ls\n\nMap + referenced textures/sky copied. The authoring document stays at its original path.\nFully restart the title (or refresh its map list), then START > choose this filename. No XEX rebuild is needed for later map/asset edits.",target);
  set_message(L"Map and assets installed. Restart the title, press START and choose the installed map. Authored source maps were not replaced.");
  modal_message(A.window,notice,L"PANELKA - map installed",MB_OK|MB_ICONINFORMATION);SetFocus(A.canvas);
  fprintf(stderr,"EDITOR DEPLOYED: %ls\n",target);fflush(stderr);
}

static void menu_item(HMENU menu,int id,const wchar_t *label,bool checked)
{
  AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0),(UINT_PTR)id,label);
}
static HMENU entity_menu(void)
{
  HMENU m=CreatePopupMenu();menu_item(m,C_SUN,L"Sun (directional + Ambient)",false);menu_item(m,C_LIGHT,L"Point light",false);menu_item(m,C_PICKUP,L"Item pickup",false);menu_item(m,C_CHECKPOINT,L"Checkpoint",false);menu_item(m,C_WAYPOINT,L"Route waypoint",false);menu_item(m,C_GOAL,L"Finish / train door",false);menu_item(m,C_OBSERVER,L"Observer (dormant)",false);return m;
}
static void popup(int menu_id,int x,int y)
{
  HMENU m=CreatePopupMenu();
  switch(menu_id) {
  case C_FILE_MENU:
    menu_item(m,C_NEW,L"New level\tCtrl+N",false);menu_item(m,C_OPEN,L"Open map...\tCtrl+O",false);AppendMenuW(m,MF_SEPARATOR,0,NULL);menu_item(m,C_SAVE,L"Save\tCtrl+S",false);menu_item(m,C_SAVE_AS,L"Save as...\tCtrl+Shift+S",false);AppendMenuW(m,MF_SEPARATOR,0,NULL);menu_item(m,C_QUIT,L"Exit",false);break;
  case C_EDIT_MENU:
    menu_item(m,C_UNDO,L"Undo\tCtrl+Z",false);menu_item(m,C_REDO,L"Redo\tCtrl+Y",false);AppendMenuW(m,MF_SEPARATOR,0,NULL);menu_item(m,C_DUP,L"Duplicate\tCtrl+D",false);menu_item(m,C_DELETE,L"Delete selection\tDel",false);menu_item(m,C_ALL,L"Select all\tCtrl+A",false);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_item(m, C_HOLLOW, L"Make Hollow...\tCtrl+H", false);
    menu_item(m, C_ROTATE, L"Rotate\tR", A.tool == TOOL_ROTATE);
    menu_item(m, C_CLIP, L"Clip plane\tShift+X", A.tool == TOOL_CLIP);
    menu_item(m, C_VERTEX, L"Vertex / edge edit\tShift+V", A.tool == TOOL_VERTEX);
    menu_item(m, C_FACE, L"Face edit / UV\tShift+A", A.tool == TOOL_FACE);
    break;
  case C_VIEW_MENU:
    menu_item(m,C_FOCUS,L"Frame selection\tF",false);menu_item(m,C_FRAME_ALL,L"Frame entire map\tHome",false);menu_item(m,C_MAXIMIZE,L"Maximize active view\tTab",A.maximized>=0);AppendMenuW(m,MF_SEPARATOR,0,NULL);
    menu_item(m, C_TEXTURE, L"Textures", A.textured);
    menu_item(m, C_GRID, L"Grid", A.show_grid);
    menu_item(m, C_SNAP, L"Snap to grid\tG", A.doc.snap);
    menu_item(m, C_CUT, L"Cutaway above work Y + 3.2m\tC", A.cutaway);
    menu_item(m, C_DETAILS, L"Legacy detail layer", A.show_details);
    menu_item(m, C_COLLIDERS, L"Invisible collision brushes", A.show_colliders);
    menu_item(m, C_EDITOR_SHOW_ALL, L"Show / unlock all editor objects", false);
    break;
  case C_CREATE_MENU:
    menu_item(m, C_CYLINDER, L"Cylinder...", false);
    menu_item(m, C_BEVEL, L"Bevel / round all box edges...", false);
    menu_item(m, C_BLOCK, L"Draw block\tB", A.tool == TOOL_BLOCK);
    menu_item(m, C_ROOM, L"Room with doorway", false);
    menu_item(m, C_CORRIDOR, L"Open-ended corridor", false);
    menu_item(m, C_FLOOR, L"Floor slab", false);
    menu_item(m, C_WALL, L"Wall", false);
    menu_item(m, C_ADD_RAMP, L"Ramp (new brush)\tShift+R", false);
    {HMENU shape=CreatePopupMenu();const wchar_t *names[]={L"Box",L"Ramp uphill +X",L"Ramp uphill -X",L"Ramp uphill +Z",L"Ramp uphill -Z"};
      const LevelBrush *b=ed_brush(&A.doc,selected_id());
      for(int i=0;i<5;i++)menu_item(shape,C_SHAPE_BOX+i,names[i],b&&b->shape==i);
      AppendMenuW(m,MF_POPUP,(UINT_PTR)shape,L"Convert selected shape");}
    menu_item(m,C_HOLLOW,L"Make Hollow...\tCtrl+H",false);
    AppendMenuW(m,MF_SEPARATOR,0,NULL);menu_item(m,C_DISPLACE,L"Displacement from selected top (5 x 5)",false);
    menu_item(m,C_SCULPT,L"Sculpt displacement vertices\tH",A.tool==TOOL_SCULPT);
    menu_item(m,C_SUBDIVIDE,L"Subdivide + round displacement\tV",false);menu_item(m,C_SMOOTH,L"Smooth displacement (same resolution)",false);
    AppendMenuW(m,MF_POPUP,(UINT_PTR)entity_menu(),L"Entity");break;
  case C_LEVEL_MENU:
    menu_item(m,C_VALIDATE,L"Validate with shared engine\tF5",false);menu_item(m,C_DEPLOY,L"Install map + assets for Xbox/Xenia...\tF6",false);
    menu_item(m,C_MAP,L"Level properties...",false);AppendMenuW(m,MF_SEPARATOR,0,NULL);
    menu_item(m, C_ASSETS, L"Asset Browser (thumbnails)...", false);
    menu_item(m,C_IMPORT_TEX,L"Import world texture / PTX...\tCtrl+I",false);menu_item(m,C_IMPORT_SKY,L"Import panoramic sky...\tCtrl+Shift+I",false);
    menu_item(m,C_SKY_YAW,L"Sky yaw (degrees)...",false);menu_item(m,C_CLEAR_SKY,L"Remove custom sky",false);break;
  case C_LIGHTING_MENU:
    menu_item(m, C_SUN, L"Add / select Sun", false);
    menu_item(m, C_SUN_AIM, L"Направить / Point At...", A.aim_sun != 0);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_item(m, C_BAKE, L"Bake static lighting...", false);
    menu_item(m, C_BAKED_PREVIEW, L"Preview baked lighting", A.preview_lighting);
    break;
  case C_HELP_MENU:menu_item(m,C_ABOUT,L"Controls & architecture",false);break;
  default:DestroyMenu(m);m=entity_menu();break;
  }
  POINT pt={x,y};ClientToScreen(A.window,&pt);int result=TrackPopupMenu(m,TPM_RETURNCMD|TPM_LEFTALIGN|TPM_TOPALIGN,pt.x,pt.y,0,A.window,NULL);DestroyMenu(m);wake_viewport();if(result)command(result);
}
static void creation_center(float c[3])
{
  EdView *v=&A.views[A.active];
  if(v->type==ED_PERSPECTIVE) {
    float p[3]={0,A.work_y,0},n[3]={0,1,0};
    if(!ev_plane(v,(float)(v->x+v->width/2),(float)(v->y+v->height/2),p,n,c)){c[0]=v->eye[0];c[2]=v->eye[2]-5;}
  } else memcpy(c,v->center,sizeof(float)*3);
  c[0]=ed_snap(&A.doc,c[0]);c[1]=A.work_y;c[2]=ed_snap(&A.doc,c[2]);
}
#include "advanced_ui.inc"
#include "lighting_ui.inc"

static void command(int id)
{
  if(id>=C_FILE_MENU&&id<=C_HELP_MENU){popup(id,246+(id-C_FILE_MENU)*59,50);return;}
  if(A.drag.mode!=DRAG_NONE&&id!=C_QUIT)return;
  if (lighting_command(id) || advanced_command(id))
    return;
  float c[3],lo[3],hi[3];bool ok=true;
  switch(id) {
    case C_NEW:if(confirm_discard()){if(ed_new_level(&A.doc)){A.path[0]=0;initial_camera();changed(true);SetFocus(A.canvas);set_message(L"New level: starter floor + one player spawn. Add rooms, corridors and entities.");}}return;
    case C_OPEN:open_dialog();return;
    case C_SAVE:save_document(false);return;
    case C_SAVE_AS:save_document(true);return;
    case C_UNDO:ok=ed_undo(&A.doc);break;
    case C_REDO:ok=ed_redo(&A.doc);break;
    case C_DUP:ok=ed_duplicate(&A.doc);if(!ok)set_message(L"Cannot duplicate: select geometry/entities, excluding the unique player spawn, finish and Sun.");break;
    case C_DELETE:ok=ed_delete(&A.doc);if(!ok)set_message(L"The unique player spawn cannot be deleted. Move it instead.");break;
    case C_ALL:ed_select_all(&A.doc);changed(false);SetFocus(A.canvas);return;
    case C_MOVE:
      A.tool = TOOL_MOVE;
      A.category = 0;
      layout();
      changed(false);
      SetFocus(A.canvas);
      return;
    case C_SCALE:
      A.tool = TOOL_SCALE;
      A.category = 0;
      layout();
      changed(false);
      SetFocus(A.canvas);
      return;
    case C_BLOCK:
      A.tool = TOOL_BLOCK;
      A.category = 0;
      layout();
      changed(false);
      SetFocus(A.canvas);
      set_message(
          L"Block tool: drag a rectangle in Top, Front or Side. W returns to Move; Esc cancels a drag.");
      return;
    case C_ROOM:case C_CORRIDOR:
      creation_center(c);
      lo[0]=c[0]-(id==C_ROOM?6:1.5f);hi[0]=c[0]+(id==C_ROOM?6:1.5f);lo[1]=c[1];hi[1]=c[1]+(id==C_ROOM?4:3);lo[2]=c[2]-(id==C_ROOM?6:4);hi[2]=c[2]+(id==C_ROOM?6:4);
      ok=ed_make_room(&A.doc,lo,hi,0.25f,id==C_CORRIDOR);A.tool=TOOL_MOVE;break;
    case C_FLOOR:case C_WALL:
      creation_center(c);lo[0]=c[0]-4;hi[0]=c[0]+4;lo[1]=c[1]-(id==C_FLOOR?0.25f:0);hi[1]=c[1]+(id==C_FLOOR?0:3);lo[2]=c[2]-(id==C_FLOOR?4:0.125f);hi[2]=c[2]+(id==C_FLOOR?4:0.125f);
      ok=ed_make_brush(&A.doc,lo,hi,id==C_FLOOR?32:3);A.tool=TOOL_MOVE;break;
    case C_ADD_RAMP:
      creation_center(c);lo[0]=c[0]-3;hi[0]=c[0]+3;lo[1]=c[1];hi[1]=c[1]+2;lo[2]=c[2]-4;hi[2]=c[2]+4;
      ok=ed_make_ramp(&A.doc,lo,hi,LS_RAMP_ZN,32);A.tool=TOOL_MOVE;set_message(L"Ramp created. Inspector type / Create > Convert selected shape sets uphill direction. W/E move and resize; Xbox collision follows the incline.");break;
    case C_SHAPE_BOX:case C_SHAPE_XP:case C_SHAPE_XN:case C_SHAPE_ZP:case C_SHAPE_ZN:
      ok=ed_set_shape(&A.doc,id-C_SHAPE_BOX);if(!ok)set_message(L"Select world brushes only. Converting a displacement back to a box/ramp discards its grid, but is undoable.");break;
    case C_HOLLOW: {
      float thickness;
      if(!ask_number(L"Make Hollow",L"Wall thickness in metres (+ inward, - outward)",L"Selected BOX world brushes become six independent walls.\nExample: +0.25 keeps outside bounds; -0.25 keeps inside bounds.",0.25f,&thickness))return;
      ok=ed_make_hollow(&A.doc,thickness);
      if(ok)set_message(L"Make Hollow: original volume replaced by six editable, non-overlapping walls. One Undo restores the solid block.");
      else error_message("Make Hollow needs selected BOX world brushes, thickness >= 0.025 m, room left inside, and enough brush budget. Ramps/displacements are not hollowable.");
      break;
    }
    case C_DISPLACE:
      ok = ed_make_displacement(&A.doc, 2);
      if (ok) {
        A.tool = TOOL_SCULPT;
        A.category = 1;
        layout();
        set_message(L"Top converted to 5 x 5 displacement. H: drag yellow vertex vertically; Shift: wider "
                    L"patch; V: smooth Subdivide to 9 x 9, then 17 x 17.");
      } else
        set_message(L"Select only box/ramp world brushes. Up to 128 solid, top-face heightfield "
                    L"displacements are supported.");
      break;
    case C_SCULPT:
      A.tool = TOOL_SCULPT;
      A.radius_brush = false;
      A.category = 1;
      layout();
      changed(false);
      SetFocus(A.canvas);
      set_message(
          L"H Point Edit: drag a yellow vertex up/down; Shift at mouse-down edits a wider patch. Radius "
          L"Brush is a separate toolbar mode. V subdivides the real grid.");
      return;
    case C_SUBDIVIDE:
      ok=ed_subdivide(&A.doc);if(ok)set_message(L"Subdivide: smoothed and doubled the displacement grid. Boundary shape preserved; Xbox uses the exact resulting triangles.");
      else set_message(L"Select displacement(s) of 5 x 5 or 9 x 9. Maximum: 17 x 17; use Create > Smooth for further rounding at the same resolution.");
      break;
    case C_SMOOTH:ok=ed_smooth_displacement(&A.doc);set_message(ok?L"Displacement smoothed. Outer boundary fixed; one Undo step.":L"Select displacement brushes first.");break;
    case C_IMPORT_TEX:import_image(false);return;
    case C_IMPORT_SKY:import_image(true);return;
    case C_DEPLOY:deploy_document();return;
    case C_CLEAR_SKY:if(ed_begin(&A.doc)){A.doc.level.sky[0]=0;A.doc.level.sky_yaw=0;ed_commit(&A.doc);changed(false);}return;
    case C_SKY_YAW: {
      float yaw;
      if(ask_number(L"Sky yaw",L"Panorama rotation in degrees",L"The same rotation is applied in the editor and on Xbox.",A.doc.level.sky_yaw*180/(float)M_PI,&yaw) && ed_begin(&A.doc)) {
        A.doc.level.sky_yaw=fmodf(yaw,360)*(float)M_PI/180;ed_commit(&A.doc);changed(false);
      }
      return;
    }
    case C_LIGHT:case C_PICKUP:case C_CHECKPOINT:case C_WAYPOINT:case C_OBSERVER:case C_GOAL: {
      creation_center(c);int type=id==C_LIGHT?LE_LIGHT:id==C_PICKUP?LE_PICKUP:id==C_CHECKPOINT?LE_CHECKPOINT:id==C_WAYPOINT?LE_WAYPOINT:id==C_GOAL?LE_GOAL:LE_OBSERVER;
      if(type==LE_LIGHT)c[1]+=2.5f;
      if(type==LE_PICKUP)c[1]+=1.0f;
      ok=ed_make_entity(&A.doc,type,c);if(!ok)set_message(L"Entity limit reached, or the map already has a unique goal.");break;
    }
    case C_FOCUS:case C_FRAME_ALL:
      ed_bounds(&A.doc,id==C_FOCUS&&A.doc.selected_count,lo,hi);for(int i=0;i<4;i++)ev_frame(&A.views[i],lo,hi);A.dirty_gl=true;SetFocus(A.canvas);return;
    case C_MAXIMIZE:A.maximized=A.maximized>=0?-1:A.active;layout_views();SetFocus(A.canvas);return;
    case C_TEXTURE:A.textured=!A.textured;break;
    case C_GRID:A.show_grid=!A.show_grid;break;
    case C_SNAP:A.doc.snap=!A.doc.snap;break;
    case C_CUT:A.cutaway=!A.cutaway;break;
    case C_DETAILS:A.show_details=!A.show_details;break;
    case C_COLLIDERS:A.show_colliders=!A.show_colliders;break;
    case C_VALIDATE:validate_document(true);return;
    case C_MAP:level_settings();return;
    case C_ENTITY_MENU:popup(id,720,101);return;
    case C_ABOUT:
      modal_message(
          A.window,
          L"PANELKA World Editor 0.6 - native Windows x64\n\nXbox game: C / XSDK / PowerPC / existing Xenos "
          L"renderer.\nPC editor only: Win32 + OpenGL. Shared PMAP 1/2/3 parser and engine validation.\n\nW "
          L"Move | E Scale | B Draw block in orthographic views\nLMB select/drag | Ctrl multi-select | Drag "
          L"empty 2D space: box selection\nRMB + WASD fly | Q/E vertical | Shift fast | MMB pan | Wheel "
          L"zoom\nF frame selection | Home frame all | Tab maximize active view\nG snap | [ / ] grid size | "
          L"PgUp/PgDn work plane Y | C cutaway\nCtrl+S save | Ctrl+O open | Ctrl+N new | Ctrl+D "
          L"duplicate\nCtrl+Z undo | Ctrl+Y redo | Delete | F5 validate\n\nScale in 2D with corner handles, "
          L"or along XYZ axes in 3D.\nLegacy non-box details are preserved as a read-only layer.\nRenderer "
          L"preview is approximate; PS1 RGB555/dithering runs in the title shader, not this preview.\n\nR Rotate | Shift+R "
          L"Ramp | Shift+A Face Edit | Shift+X Clip | Shift+V Vertex\nCylinder / Bevel in Geometry | "
          L"Materials > Asset Browser\nNew: Ctrl+H Make Hollow | H sculpt | V Subdivide\nCtrl+I texture | "
          L"Ctrl+Shift+I sky | F6 install map + assets\nGame: START opens the map selector.\n\nSee "
          L"docs/EDITOR.md and docs/BUILD.md in the source package.",
          L"Controls & architecture", MB_OK | MB_ICONINFORMATION);
      return;
    case C_QUIT:SendMessageW(A.window,WM_CLOSE,0,0);return;
    default:return;
  }
  if(ok)changed(true);else MessageBeep(MB_ICONWARNING);
  SetFocus(A.canvas);
}

/* -------------------------- Pointer and keyboard tools ----------------- */
static int view_at(int x,int y)
{
  for(int i=0;i<4;i++){const EdView *v=&A.views[i];if(v->width>0&&x>=v->x&&x<v->x+v->width&&y>=v->y-HEADER&&y<v->y+v->height)return i;}return -1;
}
static uint32_t pick_at(const EdView *v,int x,int y)
{
  uint32_t id=ev_pick(v,&A.doc,(float)x,(float)y,A.show_colliders);
  if(v->type!=ED_PERSPECTIVE||!A.cutaway||ed_entity(&A.doc,id))return id;
  float o[3],d[3],best=1e30f;ev_ray(v,(float)x,(float)y,o,d);id=0;
  float cut=A.work_y+3.2f;
  if(o[1]>cut) {
    if(d[1]>=0)return 0;
    float t=(cut-o[1])/d[1]+0.001f;for(int k=0;k<3;k++)o[k]+=d[k]*t;
  }
  for(int i=0;i<A.doc.level.brush_count;i++) {
    const LevelBrush *b = &A.doc.level.brushes[i];
    if (!ed_selectable(&A.doc, b->id) || (b->hidden && !A.show_colliders) || b->min[1] >= cut)
      continue;
    float distance;
    if (geo_pick(b, level_displacement_const(&A.doc.level, b->id), level_convex_const(&A.doc.level, b->id), o,
                 d, &distance, NULL) &&
        o[1] + d[1] * distance <= cut + 0.001f && distance < best) {
      best = distance;
      id = b->id;
    }
  }
  return id;
}
static void end_drag(bool cancel)
{
  int mode=A.drag.mode;A.drag.mode=DRAG_NONE;ReleaseCapture();
  if (mode == DRAG_MOVE || mode == DRAG_SCALE || mode == DRAG_SCULPT || mode == DRAG_ROTATE ||
      mode == DRAG_VERTEX || mode == DRAG_BRUSH) {
    if(cancel)ed_cancel(&A.doc);else ed_commit(&A.doc);
    changed(true);
  } else
    A.dirty_gl = true;
}
static void start_look(int x,int y)
{
  int i=view_at(x,y);if(i<0)return;A.active=i;SetFocus(A.canvas);
  if(i!=ED_PERSPECTIVE) {
    A.drag.mode=DRAG_PAN;A.drag.view=i;A.drag.last_x=x;A.drag.last_y=y;SetCapture(A.canvas);return;
  }
  A.right_mouse=true;SetCapture(A.canvas);ShowCursor(FALSE);
  const EdView *v=&A.views[0];POINT p={v->x+v->width/2,v->y+v->height/2};ClientToScreen(A.canvas,&p);SetCursorPos(p.x,p.y);
  A.dirty_gl=true;
}
static void stop_look(void)
{
  if(A.right_mouse){A.right_mouse=false;ShowCursor(TRUE);ReleaseCapture();}
  memset(A.keys,0,sizeof A.keys);
}
static void left_down(int x,int y)
{
  int index=view_at(x,y);if(index<0)return;
  A.active=index;SetFocus(A.canvas);A.dirty_gl=true;
  EdView *v=&A.views[index];if(y<v->y)return;
  if (lighting_point_at(v, x, y)) return;
  A.drag.view=index;A.drag.start_x=A.drag.last_x=x;A.drag.start_y=A.drag.last_y=y;A.drag.axis=-1;A.drag.corner=-1;A.drag.additive=ctrl();
  float r[3],u[3],f[3];ev_basis(v,r,u,f);
  A.drag.invalid = false;
  if (advanced_down(v, index, x, y))
    return;
  if(A.tool==TOOL_BLOCK) {
    if(!index){set_message(L"Draw new blocks in Top, Front or Side. The third dimension starts at the work plane / view depth.");return;}
    memcpy(A.drag.normal,f,sizeof f);memcpy(A.drag.center,v->center,sizeof v->center);if(index==ED_TOP)A.drag.center[1]=A.work_y;
    if(!ev_plane(v,(float)x,(float)y,A.drag.center,f,A.drag.point))return;
    for(int k=0;k<3;k++)A.drag.point[k]=ed_snap(&A.doc,A.drag.point[k]);
    memcpy(A.drag.preview_lo,A.drag.point,sizeof A.drag.point);memcpy(A.drag.preview_hi,A.drag.point,sizeof A.drag.point);
    int depth=index==ED_TOP?1:index==ED_FRONT?2:0;A.drag.preview_hi[depth]+=index==ED_TOP?3.0f:1.0f;
    A.drag.mode=DRAG_CREATE;SetCapture(A.canvas);return;
  }
  if(A.tool==TOOL_SCULPT) {
    LevelBrush *b=ed_brush(&A.doc,selected_id());
    if(!b || b->shape!=LS_DISPLACEMENT) {
      uint32_t hit=pick_at(v,x,y);LevelBrush *candidate=ed_brush(&A.doc,hit);
      if(!candidate || candidate->shape!=LS_DISPLACEMENT){set_message(L"Select a displacement, or Create > Displacement from a selected box/ramp first.");return;}
      select_id(hit,false);b=ed_brush(&A.doc,hit);
    }
    const LevelDisplacement *grid=level_displacement_const(&A.doc.level,b->id);if(!grid)return;
    int m=1<<grid->power,bx=-1,bz=-1;float best=13,position[3]={0};
    for(int z=0;z<=m;z++)for(int xx=0;xx<=m;xx++) {
      float p[3]={b->min[0]+(b->max[0]-b->min[0])*(float)xx/m,0,b->min[2]+(b->max[2]-b->min[2])*(float)z/m};
      p[1]=geo_top(b->min,b->max,b->shape,grid,p[0],p[2],NULL);float sx,sy;
      if(ev_project(v,p,&sx,&sy,NULL)){float dist=hypotf(sx-x,sy-y);if(dist<best){best=dist;bx=xx;bz=z;memcpy(position,p,sizeof p);}}
    }
    if(bx<0){set_message(L"H sculpt: click a yellow grid vertex and drag vertically. Shift moves a wider patch.");return;}
    float sx,sy,ex,ey,up[3]={position[0],position[1]+1,position[2]};
    A.drag.sculpt_scale=v->half_height*2/fmaxf(1,(float)v->height);
    if(ev_project(v,position,&sx,&sy,NULL)&&ev_project(v,up,&ex,&ey,NULL) && hypotf(ex-sx,ey-sy)>2)A.drag.sculpt_scale=1/hypotf(ex-sx,ey-sy);
    A.drag.brush_id=b->id;A.drag.vx=bx;A.drag.vz=bz;A.drag.sculpt_radius=shift()?2.5f:0;
    if(ed_begin(&A.doc)){A.drag.mode=DRAG_SCULPT;SetCapture(A.canvas);}return;
  }
  if(A.doc.selected_count) {
    ed_bounds(&A.doc,true,A.drag.lo,A.drag.hi);for(int k=0;k<3;k++)A.drag.center[k]=(A.drag.lo[k]+A.drag.hi[k])*0.5f;
    A.drag.length=gizmo_length(v,A.drag.center);
    if(A.tool==TOOL_SCALE&&index) {
      for(int j=0;j<8;j++) {
        float p[3],sx,sy;for(int k=0;k<3;k++)p[k]=(j>>k&1)?A.drag.hi[k]:A.drag.lo[k];
        if(ev_project(v,p,&sx,&sy,NULL)&&hypotf(sx-x,sy-y)<=8){A.drag.corner=j;break;}
      }
    }
    A.drag.axis=ev_axis_hit(v,A.drag.center,A.drag.length,(float)x,(float)y);
    if(A.drag.corner>=0||A.drag.axis>=0) {
      memcpy(A.drag.normal,f,sizeof f);ev_plane(v,(float)x,(float)y,A.drag.center,f,A.drag.point);
      if(ed_begin(&A.doc)){A.drag.mode=A.tool==TOOL_SCALE?DRAG_SCALE:DRAG_MOVE;SetCapture(A.canvas);}return;
    }
  }
  uint32_t id=pick_at(v,x,y);
  if(ctrl()){select_id(id,true);return;}
  if(id) {
    if(!ed_selected(&A.doc,id))select_id(id,false);
    ed_bounds(&A.doc,true,A.drag.lo,A.drag.hi);for(int k=0;k<3;k++)A.drag.center[k]=(A.drag.lo[k]+A.drag.hi[k])*0.5f;
    memcpy(A.drag.normal,f,sizeof f);ev_plane(v,(float)x,(float)y,A.drag.center,f,A.drag.point);
    if(ed_begin(&A.doc)){A.drag.mode=DRAG_MOVE;SetCapture(A.canvas);}
  } else {
    ed_clear_selection(&A.doc);changed(false);
    if(index){A.drag.mode=DRAG_MARQUEE;SetCapture(A.canvas);}
  }
}
static void pointer_move(int x,int y)
{
  if(A.right_mouse) {
    EdView *v=&A.views[0];int cx=v->x+v->width/2,cy=v->y+v->height/2;
    int dx=x-cx,dy=y-cy;if(!dx&&!dy)return;
    v->yaw+=(float)dx*0.004f;v->pitch=clampf(v->pitch-(float)dy*0.004f,-1.5f,1.5f);
    POINT p={cx,cy};ClientToScreen(A.canvas,&p);SetCursorPos(p.x,p.y);A.dirty_gl=true;return;
  }
  if (advanced_move(x, y))
    return;
  if(!A.drag.mode)return;
  EdView *v=&A.views[A.drag.view];int dx=x-A.drag.last_x,dy=y-A.drag.last_y;A.drag.last_x=x;A.drag.last_y=y;
  if(A.drag.mode==DRAG_PAN) {
    float r[3],u[3],f[3];ev_basis(v,r,u,f);float scale=v->type==ED_PERSPECTIVE?0.04f:v->half_height*2/(float)v->height;
    for(int k=0;k<3;k++)if(v->type==ED_PERSPECTIVE)v->eye[k]-=(r[k]*(float)dx-u[k]*(float)dy)*scale;else v->center[k]-=(r[k]*(float)dx-u[k]*(float)dy)*scale;
  } else if(A.drag.mode==DRAG_SCULPT) {
    float delta=ed_snap(&A.doc,((float)A.drag.start_y-y)*A.drag.sculpt_scale);
    ed_sculpt_drag(&A.doc,A.drag.brush_id,A.drag.vx,A.drag.vz,delta,A.drag.sculpt_radius);A.dirty_geometry=true;
  } else if(A.drag.mode==DRAG_MARQUEE) {
    A.dirty_gl=true;return;
  } else {
    float p[3],delta[3]={0,0,0};
    if(A.drag.axis>=0) {
      float c[3]={A.drag.center[0],A.drag.center[1],A.drag.center[2]},sx,sy,ex,ey;
      c[A.drag.axis]+=1;
      if(!ev_project(v,A.drag.center,&sx,&sy,NULL)||!ev_project(v,c,&ex,&ey,NULL))return;
      float vx=ex-sx,vy=ey-sy,den=vx*vx+vy*vy;if(den<1e-5f)return;
      delta[A.drag.axis]=ed_snap(&A.doc,(((float)x-A.drag.start_x)*vx+((float)y-A.drag.start_y)*vy)/den);
    } else {
      if(!ev_plane(v,(float)x,(float)y,A.drag.center,A.drag.normal,p))return;
      for(int k=0;k<3;k++)delta[k]=ed_snap(&A.doc,p[k]-A.drag.point[k]);
    }
    if(A.drag.mode==DRAG_CREATE) {
      if(!ev_plane(v,(float)x,(float)y,A.drag.center,A.drag.normal,p))return;
      int depth=v->type==ED_TOP?1:v->type==ED_FRONT?2:0;
      for(int k=0;k<3;k++) {
        if(k==depth){A.drag.preview_lo[k]=A.drag.point[k];A.drag.preview_hi[k]=A.drag.point[k]+(depth==1?3:1);}
        else {float value=ed_snap(&A.doc,p[k]);A.drag.preview_lo[k]=fminf(A.drag.point[k],value);A.drag.preview_hi[k]=fmaxf(A.drag.point[k],value);}
      }
    } else if(A.drag.mode==DRAG_MOVE)ed_translate(&A.doc,delta);
    else if(A.drag.mode==DRAG_SCALE) {
      float lo[3],hi[3];memcpy(lo,A.drag.lo,sizeof lo);memcpy(hi,A.drag.hi,sizeof hi);
      for(int k=0;k<3;k++) {
        if(A.drag.axis>=0&&k!=A.drag.axis)continue;
        if(A.drag.axis<0&&fabsf(A.drag.normal[k])>0.5f)continue;
        if(A.drag.axis>=0||(A.drag.corner>>k&1))hi[k]=fmaxf(lo[k]+0.05f,A.drag.hi[k]+delta[k]);
        else lo[k]=fminf(hi[k]-0.05f,A.drag.lo[k]+delta[k]);
      }
      ed_resize(&A.doc,lo,hi);
    }
    if(A.drag.mode!=DRAG_CREATE)A.dirty_geometry=true;
  }
  A.dirty_gl=true;
}
static void left_up(int x,int y)
{
  if (advanced_up(x, y))
    return;
  if(!A.drag.mode)return;
  pointer_move(x,y);int mode=A.drag.mode;
  if(mode==DRAG_CREATE) {
    float lo[3],hi[3];memcpy(lo,A.drag.preview_lo,sizeof lo);memcpy(hi,A.drag.preview_hi,sizeof hi);
    end_drag(false);
    if (ed_make_brush(&A.doc, lo, hi, A.paint_material)) {
      changed(true);
      set_message(L"Block created. Use W to move or E to scale it; set exact dimensions in the Inspector.");
    } else
      set_message(L"Block cancelled: drag a non-zero rectangle within the brush budget.");
  } else if(mode==DRAG_MARQUEE) {
    float x0=(float)(x<A.drag.start_x?x:A.drag.start_x),x1=(float)(x>A.drag.start_x?x:A.drag.start_x),y0=(float)(y<A.drag.start_y?y:A.drag.start_y),y1=(float)(y>A.drag.start_y?y:A.drag.start_y);
    const EdView *v=&A.views[A.drag.view];
    if(!A.drag.additive)ed_clear_selection(&A.doc);
    for(int i=0;i<A.doc.level.brush_count;i++) {
      const LevelBrush *b = &A.doc.level.brushes[i];
      if (!ed_selectable(&A.doc, b->id) || (b->hidden && !A.show_colliders))
        continue;
      bool inside=true;
      for(int j=0;j<8&&inside;j++){float p[3],sx,sy;for(int k=0;k<3;k++)p[k]=(j>>k&1)?b->max[k]:b->min[k];if(!ev_project(v,p,&sx,&sy,NULL)||sx<x0||sx>x1||sy<y0||sy>y1)inside=false;}
      if(inside&&!ed_selected(&A.doc,b->id))ed_select(&A.doc,b->id,true);
    }
    for(int i=0;i<A.doc.level.entity_count;i++){float sx,sy;const LevelEntity *e=&A.doc.level.entities[i];if(ev_project(v,e->pos,&sx,&sy,NULL)&&sx>=x0&&sx<=x1&&sy>=y0&&sy<=y1&&!ed_selected(&A.doc,e->id))ed_select(&A.doc,e->id,true);}
    end_drag(false);changed(false);
  } else end_drag(false);
}
static void wheel(int x,int y,int delta)
{
  int i=view_at(x,y);if(i<0)return;A.active=i;EdView *v=&A.views[i];
  if (A.tool == TOOL_SCULPT && ctrl()) {
    A.brush_radius = clampf(A.brush_radius * powf(1.25f, (float)delta / 120), 0.125f, 64);
    wchar_t value[48];
    swprintf(value, 48, L"%.4g", (double)A.brush_radius);
    SetWindowTextW(A.opts[O_RADIUS], value);
    A.dirty_gl = true;
    return;
  }
  if(!i) {
    float r[3],u[3],f[3];ev_basis(v,r,u,f);for(int k=0;k<3;k++)v->eye[k]+=f[k]*(float)delta/120*2.5f;
  } else {
    float r[3],u[3],f[3],before[3],after[3];ev_basis(v,r,u,f);ev_plane(v,(float)x,(float)y,v->center,f,before);
    v->half_height=clampf(v->half_height*powf(0.82f,(float)delta/120),0.15f,12000);
    ev_plane(v,(float)x,(float)y,v->center,f,after);for(int k=0;k<3;k++)v->center[k]+=before[k]-after[k];
  }
  A.dirty_gl=true;
}
static void key_down(WPARAM key)
{
  if(key<256)A.keys[key]=true;
  if(A.right_mouse)return;
  switch(key) {
  case VK_ESCAPE:
    if (A.aim_sun) { A.aim_sun = 0; set_message(L"Sun Point At cancelled."); A.dirty_gl = true; }
    else if (A.drag.mode)
      end_drag(true);
    else if (A.clip_ready) {
      A.clip_ready = false;
      A.dirty_gl = true;
    } else {
      ed_clear_selection(&A.doc);
      changed(false);
    }
    break;
  case 'W':
    command(C_MOVE);
    break;
  case 'E':
    command(C_SCALE);
    break;
  case 'B':
    command(C_BLOCK);
    break;
  case 'F':
    command(C_FOCUS);
    break;
  case 'G':
    command(C_SNAP);
    break;
  case 'C':
    command(C_CUT);
    break;
  case 'H':
    command(C_SCULPT);
    break;
  case 'V':
    command(shift() ? C_VERTEX : C_SUBDIVIDE);
    break;
  case 'R':
    command(shift() ? C_ADD_RAMP : C_ROTATE);
    break;
  case 'A':
    if (shift())
      command(C_FACE);
    break;
  case 'X':
    if (shift())
      command(C_CLIP);
    break;
  case VK_RETURN:
    if (A.tool == TOOL_CLIP)
      command(C_CLIP_APPLY);
    else if (A.tool == TOOL_ROTATE)
      command(C_ROTATE_APPLY);
    break;
  case VK_F6:
    command(C_DEPLOY);
    break;
  case VK_HOME:
    command(C_FRAME_ALL);
    break;
  case VK_TAB:
    command(C_MAXIMIZE);
    break;
  case VK_DELETE:
    command(C_DELETE);
    break;
  case VK_F5:
    command(C_VALIDATE);
    break;
  case VK_OEM_4:
    command(C_GRID_DOWN);
    break;
  case VK_OEM_6:
    command(C_GRID_UP);
    break;
  case VK_PRIOR:
    A.work_y += A.doc.grid;
    changed(false);
    break;
  case VK_NEXT:
    A.work_y -= A.doc.grid;
    changed(false);
    break;
  case VK_LEFT:
  case VK_RIGHT:
  case VK_UP:
  case VK_DOWN: {
    if (!A.doc.selected_count)
      break;
    float r[3], u[3], f[3], d[3];
    ev_basis(&A.views[A.active], r, u, f);
    float sign = (key == VK_LEFT || key == VK_DOWN) ? -1 : 1;
    for (int k = 0; k < 3; k++)
      d[k] = (key == VK_LEFT || key == VK_RIGHT ? r[k] : u[k]) * A.doc.grid * sign * (shift() ? 4 : 1);
    ed_nudge(&A.doc, d);
    changed(true);
    break;
  }
    default:break;
  }
}
static void camera_tick(float dt)
{
  if(!A.right_mouse)return;
  EdView *v=&A.views[0];float r[3],u[3],f[3];ev_basis(v,r,u,f);
  float front=(A.keys['W']?1.0f:0)-(A.keys['S']?1.0f:0),side=(A.keys['D']?1.0f:0)-(A.keys['A']?1.0f:0),vertical=(A.keys['E']?1.0f:0)-(A.keys['Q']?1.0f:0);
  float speed=(shift()?36.0f:10.0f)*dt;
  for(int k=0;k<3;k++)v->eye[k]+=(f[k]*front+r[k]*side+(k==1?vertical:0))*speed;
  if(front||side||vertical)A.dirty_gl=true;
}

static LRESULT CALLBACK canvas_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
  /* A disabled parent stops real input; also reject queued input while the
   * immutable worker owns the global engine mesher. WM_PAINT is validated
   * normally, but render() cannot rebuild/read its transient mesh. */
  if (lighting_busy() && ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                          msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR)) return 0;
  switch(msg) {
    case WM_SIZE:
      A.canvas_w=LOWORD(lp);A.canvas_h=HIWORD(lp);layout_views();
      if(A.rc){wglMakeCurrent(NULL,NULL);wglMakeCurrent(A.dc,A.rc);}
      return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT p;BeginPaint(h,&p);EndPaint(h,&p);A.dirty_gl=true;render();return 0;}
    case WM_LBUTTONDOWN:left_down(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;
    case WM_LBUTTONUP:left_up(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;
    case WM_LBUTTONDBLCLK:command(C_MAXIMIZE);return 0;
    case WM_RBUTTONDOWN:start_look(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;
    case WM_RBUTTONUP:if(A.right_mouse)stop_look();else if(A.drag.mode==DRAG_PAN)end_drag(false);return 0;
    case WM_MBUTTONDOWN:{int i=view_at(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));if(i<0)return 0;SetFocus(h);A.active=i;A.drag.mode=DRAG_PAN;A.drag.view=i;A.drag.last_x=GET_X_LPARAM(lp);A.drag.last_y=GET_Y_LPARAM(lp);SetCapture(h);return 0;}
    case WM_MBUTTONUP:if(A.drag.mode==DRAG_PAN)end_drag(false);return 0;
    case WM_MOUSEMOVE:pointer_move(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;
    case WM_MOUSEWHEEL:{POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&p);wheel(p.x,p.y,GET_WHEEL_DELTA_WPARAM(wp));return 0;}
    case WM_KEYDOWN:if(!lighting_busy())key_down(wp);return 0;
    case WM_KEYUP:if(wp<256)A.keys[wp]=false;return 0;
    case WM_KILLFOCUS:stop_look();if(A.drag.mode)end_drag(true);return 0;
    case WM_CAPTURECHANGED:if(A.right_mouse)stop_look();if(A.drag.mode)end_drag(true);return 0;
    case WM_CONTEXTMENU:return 0;
    case WM_GETDLGCODE:return DLGC_WANTARROWS|DLGC_WANTTAB|DLGC_WANTCHARS;
    default:return DefWindowProcW(h,msg,wp,lp);
  }
}
static HWND control(const wchar_t *type,const wchar_t *label,DWORD style,int id)
{
  HWND h=CreateWindowExW(!wcscmp(type,L"EDIT")?WS_EX_CLIENTEDGE:0,type,label,WS_CHILD|WS_VISIBLE|style,0,0,10,10,A.window,(HMENU)(INT_PTR)id,A.instance,NULL);SendMessageW(h,WM_SETFONT,(WPARAM)A.font,TRUE);if(!wcscmp(type,L"EDIT"))SetWindowSubclass(h,edit_shortcuts,1,0);return h;
}
static void create_controls(void)
{
  A.canvas=CreateWindowExW(0,L"PanelkaCanvas",L"3D viewport",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|WS_TABSTOP,0,0,800,600,A.window,NULL,A.instance,NULL);
  A.filter=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,ID_FILTER);SendMessageW(A.filter,EM_SETCUEBANNER,0,(LPARAM)L"Filter objects...");SendMessageW(A.filter,EM_LIMITTEXT,127,0);
  A.list=control(L"LISTBOX",L"",LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_EXTENDEDSEL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP,ID_LIST);SendMessageW(A.list,LB_SETITEMHEIGHT,0,26);
  for(int i=0;i<P_COUNT;i++) {
    if(i==P_MATERIAL||i==P_KIND)A.prop[i]=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,1000+i);
    else if(i==P_C1||i==P_C2)A.prop[i]=control(L"BUTTON",L"",BS_AUTOCHECKBOX|WS_TABSTOP,1000+i);
    else if(i==P_APPLY)A.prop[i]=control(L"BUTTON",L"Apply properties",BS_OWNERDRAW|WS_TABSTOP,1000+i);
    else A.prop[i]=control(L"EDIT",L"",WS_TABSTOP|(i==P_HINT?ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL:ES_AUTOHSCROLL),1000+i);
    if(i!=P_MATERIAL&&i!=P_KIND&&i!=P_C1&&i!=P_C2&&i!=P_APPLY)SendMessageW(A.prop[i],EM_LIMITTEXT,i==P_HINT?191:i==P_NAME?63:31,0);
  }
  for(unsigned i=0;i<sizeof materials/sizeof materials[0];i++)SendMessageW(A.prop[P_MATERIAL],CB_ADDSTRING,0,(LPARAM)material_names[i]);
  advanced_controls(); lighting_controls();
  DragAcceptFiles(A.window,TRUE);
}
static void draw_list_item(const DRAWITEMSTRUCT *d)
{
  if(d->itemID==(UINT)-1)return;
  uint32_t id=(uint32_t)d->itemData;bool selected=ed_selected(&A.doc,id);RECT r=d->rcItem;
  fill(d->hDC,r,selected?RGB(65,55,39):COL_BG);
  if(selected){RECT bar={r.left,r.top,r.left+3,r.bottom};fill(d->hDC,bar,COL_ACCENT);}
  LevelBrush *b=ed_brush(&A.doc,id);LevelEntity *e=ed_entity(&A.doc,id);wchar_t name[128];utf8_to_wide(b?b->name:e?e->name:"?",name,128);
  unsigned flags = b ? b->editor_flags : e ? e->editor_flags : 0;
  COLORREF color = flags & EDITOR_HIDDEN ? COL_MUTED : selected ? COL_ACCENT : COL_TEXT;
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HGDIOBJ oldpen = SelectObject(d->hDC, pen), oldbrush = SelectObject(d->hDC, GetStockObject(NULL_BRUSH));
  Ellipse(d->hDC, r.left + 6, r.top + 8, r.left + 23, r.top + 18);
  if (flags & EDITOR_HIDDEN) {
    MoveToEx(d->hDC, r.left + 6, r.top + 20, NULL);
    LineTo(d->hDC, r.left + 24, r.top + 5);
  } else
    Ellipse(d->hDC, r.left + 12, r.top + 10, r.left + 17, r.top + 16);
  Rectangle(d->hDC, r.left + 32, r.top + 12, r.left + 43, r.top + 21);
  Arc(d->hDC, r.left + 33, r.top + 4, r.left + 42, r.top + 17,
      flags & EDITOR_LOCKED ? r.left + 33 : r.left + 39, r.top + 13, r.left + 42, r.top + 13);
  SelectObject(d->hDC, oldbrush);
  SelectObject(d->hDC, oldpen);
  DeleteObject(pen);
  text(d->hDC, A.font, r.left + 51, r.top, r.right - r.left - 55, r.bottom - r.top, color, name);
}
static LRESULT CALLBACK main_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
  switch(msg) {
    case WM_CREATE:A.window=h;create_controls();return 0;
    case WM_SIZE:layout();return 0;
    case WM_KEYDOWN:if(!lighting_busy())key_down(wp);return 0;
    case WM_KEYUP:if(wp<256)A.keys[wp]=false;return 0;
    case WM_GETMINMAXINFO:{MINMAXINFO *m=(MINMAXINFO *)lp;m->ptMinTrackSize.x=1120;m->ptMinTrackSize.y=720;return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT p;HDC dc=BeginPaint(h,&p);RECT c;GetClientRect(h,&c);HDC buffer=CreateCompatibleDC(dc);HBITMAP image=CreateCompatibleBitmap(dc,c.right,c.bottom);HGDIOBJ old=SelectObject(buffer,image);paint_main(buffer);BitBlt(dc,0,0,c.right,c.bottom,buffer,0,0,SRCCOPY);SelectObject(buffer,old);DeleteObject(image);DeleteDC(buffer);EndPaint(h,&p);return 0;}
    case WM_LBUTTONDOWN:{int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);for(int i=0;i<A.button_count;i++)if(PtInRect(&A.buttons[i].rect,(POINT){x,y})){command(A.buttons[i].command);break;}return 0;}
    case WM_COMMAND:{if(lighting_busy())return 0;int id=LOWORD(wp),notice=HIWORD(wp);
      if (advanced_notification(id, notice))
        return 0;
      if(id==ID_FILTER&&notice==EN_CHANGE&&!A.refreshing){refresh_list();return 0;}
      if(id==ID_LIST&&!A.refreshing) {
        if (notice == LBN_SELCHANGE) {
          int rows[ED_MAX_SELECTION];
          LRESULT count = SendMessageW(A.list, LB_GETSELITEMS, ED_MAX_SELECTION, (LPARAM)rows);
          ed_clear_selection(&A.doc);
          for (int i = 0; i < count; i++) {
            uint32_t object = (uint32_t)SendMessageW(A.list, LB_GETITEMDATA, (WPARAM)rows[i], 0);
            if (object && ed_selectable(&A.doc, object))
              ed_select(&A.doc, object, true);
          }
          refresh_properties();
          A.dirty_gl = true;
          InvalidateRect(h, NULL, FALSE);
          return 0;
        }
        if(notice==LBN_DBLCLK){command(C_FOCUS);SetFocus(A.canvas);return 0;}
      }
      if(id==1000+P_APPLY&&notice==BN_CLICKED){apply_properties();return 0;}
      if(id>=1000&&id<1000+P_COUNT)return 0;
      command(id);return 0;
    }
    case WM_DRAWITEM:{const DRAWITEMSTRUCT *d=(const DRAWITEMSTRUCT *)lp;
      if(d->CtlID==ID_LIST){draw_list_item(d);return TRUE;}
      if (d->CtlID == 1000 + P_APPLY) {
        fill(d->hDC, d->rcItem, IsWindowEnabled(A.prop[P_APPLY]) ? COL_ACCENT : COL_FIELD);
        text(d->hDC, A.bold, d->rcItem.left + 16, d->rcItem.top, d->rcItem.right - d->rcItem.left - 20,
             d->rcItem.bottom - d->rcItem.top, IsWindowEnabled(A.prop[P_APPLY]) ? COL_BG : COL_MUTED,
             A.tool == TOOL_FACE ? L"Apply face / UV" : L"Apply properties");
        return TRUE;
      }
      break;
    }
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:
      SetTextColor((HDC)wp,COL_TEXT);SetBkColor((HDC)wp,COL_FIELD);return (LRESULT)A.field_brush;
    case WM_DROPFILES:{HDROP drop=(HDROP)wp;if(lighting_busy()){DragFinish(drop);return 0;}wchar_t path[32768];if(DragQueryFileW(drop,0,path,32768)&&confirm_discard())open_path(path);DragFinish(drop);return 0;}
    case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE){stop_look();if(A.drag.mode)end_drag(true);}return 0;
    case WM_TIMER:if(lighting_busy())return 0;{static ULONGLONG last=0;ULONGLONG now=GetTickCount64();float dt=last?clampf((float)(now-last)*0.001f,0,0.05f):0.016f;last=now;camera_tick(dt);render();return 0;}
    case WM_CLOSE:if(lighting_busy()){lighting_cancel_job();return 0;}stop_look();if(A.drag.mode)end_drag(true);if(confirm_discard())DestroyWindow(h);return 0;
    case WM_DESTROY:
      KillTimer(h,1);if(A.rc){wglMakeCurrent(A.dc,A.rc);glDeleteTextures(1, &A.light_texture);glDeleteTextures(3,A.atlas);glDeleteLists(A.lists,6);glDeleteLists(A.font_list,96);wglMakeCurrent(NULL,NULL);wglDeleteContext(A.rc);ReleaseDC(A.canvas,A.dc);A.rc=NULL;}
      ed_free(&A.doc);PostQuitMessage(0);return 0;
    default:break;
  }
  return DefWindowProcW(h,msg,wp,lp);
}

static int headless(int argc,wchar_t **argv)
{
  if(argc<3)return -1;
  bool roundtrip=!wcscmp(argv[1],L"--roundtrip"),validate=!wcscmp(argv[1],L"--validate");
  if(!roundtrip&&!validate)return -1;
  if(roundtrip&&argc<4)return 2;
  char path[32768];if(!wide_to_utf8(argv[2],path,sizeof path))return 2;
  Level l;level_init(&l);LevelError e;
  if(!level_load(path,&l,&e)){fprintf(stderr,"WINDOWS MAP ERROR: %s\n",e.message);level_free(&l);return 1;}
  char asset_message[512];AssetSet *asset_set=NULL;
  if(!assets_prepare(&l,path,&asset_set,asset_message,sizeof asset_message)){fprintf(stderr,"WINDOWS ASSET ERROR: %s\n",asset_message);level_free(&l);return 1;}
  assets_commit(asset_set);
  if(!world_build_level(&l)){fprintf(stderr,"WINDOWS MAP ERROR: engine budget exceeded\n");level_free(&l);return 1;}
  if(roundtrip) {
    if(!ew_copy_assets(&l,argv[2],argv[3],asset_message,sizeof asset_message)){fprintf(stderr,"WINDOWS ASSET COPY ERROR: %s\n",asset_message);level_free(&l);return 1;}
    if(!wide_to_utf8(argv[3],path,sizeof path)||!level_save(path,&l,&e)){fprintf(stderr,"WINDOWS MAP WRITE ERROR: %s\n",e.message);level_free(&l);return 1;}
  }
  GameMesh mesh;game_world_mesh(&mesh);fprintf(stderr,"WINDOWS MAP OK: %s; %d brushes; %d entities; %u engine quads%s\n",l.name,l.brush_count,l.entity_count,mesh.index_count/6,roundtrip?"; roundtrip saved":"");
  level_free(&l);return 0;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR cmdline,int show)
{
  (void)previous;(void)cmdline;
  int argc=0;wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);int result=headless(argc,argv);
  if(result>=0){LocalFree(argv);return result;}
  CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
  SetProcessDPIAware();A.instance=instance;ed_init(&A.doc);A.maximized=-1;
  A.show_grid = A.show_details = A.textured = A.preview_lighting = true;
  A.cutaway = false;
  A.radius_brush = true;
  A.brush_radius = 2;
  A.brush_strength = 1;
  A.rotate_step = 15;
  A.rotate_axis = 1;
  A.clip_keep = 2;
  A.face_index = -1;
  A.paint_material = 3;
  A.font=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  A.small=CreateFontW(-11,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  A.bold=CreateFontW(-14,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  A.title=CreateFontW(-20,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  A.mono=CreateFontW(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Consolas");
  A.panel_brush=CreateSolidBrush(COL_PANEL);A.field_brush=CreateSolidBrush(COL_FIELD);
  INITCOMMONCONTROLSEX common = {sizeof common, ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&common);
  WNDCLASSW wc={0};wc.lpfnWndProc=canvas_proc;wc.style=CS_OWNDC|CS_DBLCLKS;wc.hInstance=instance;wc.lpszClassName=L"PanelkaCanvas";wc.hCursor=LoadCursorW(NULL,IDC_ARROW);RegisterClassW(&wc);
  wc.lpfnWndProc=main_proc;wc.style=CS_DBLCLKS;wc.lpszClassName=L"PanelkaEditor";wc.hIcon=LoadIconW(NULL,IDI_APPLICATION);RegisterClassW(&wc);
  RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);int width=work.right-work.left-40,height=work.bottom-work.top-40;if(width>1560)width=1560;if(height>960)height=960;
  A.window=CreateWindowExW(WS_EX_ACCEPTFILES,wc.lpszClassName,L"PANELKA World Editor",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,work.left+20,work.top+20,width,height,NULL,NULL,instance,NULL);
  if(!A.window){LocalFree(argv);return 1;}
  HMODULE dwm=LoadLibraryW(L"dwmapi.dll");if(dwm){typedef HRESULT (WINAPI *DwmAttribute)(HWND,DWORD,LPCVOID,DWORD);DwmAttribute fn=(DwmAttribute)(void *)GetProcAddress(dwm,"DwmSetWindowAttribute");if(fn){BOOL dark=TRUE;fn(A.window,20,&dark,sizeof dark);}FreeLibrary(dwm);}
  layout();ShowWindow(A.window,show);UpdateWindow(A.window);
  if(!init_gl()){modal_message(A.window,L"Could not create an OpenGL 1.1 context. Install your graphics driver and restart the editor.",L"PANELKA - graphics unavailable",MB_OK|MB_ICONERROR);DestroyWindow(A.window);LocalFree(argv);return 1;}
  A.ready=true;
  bool loaded=false;
  if(argc>=2)loaded=open_path(argv[1]);
  else {
    wchar_t path[32768];GetModuleFileNameW(instance,path,32768);wchar_t *end=wcsrchr(path,L'\\');if(end)*(end+1)=0;
    wcscat(path,L"levels\\workshop.pmap");
    if(GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)loaded=open_path(path);
    else {
      GetModuleFileNameW(instance,path,32768);end=wcsrchr(path,L'\\');if(end)*(end+1)=0;wcscat(path,L"..\\levels\\workshop.pmap");
      if(GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)loaded=open_path(path);
    }
  }
  if(!loaded){ed_new_level(&A.doc);initial_camera();changed(true);}
  LocalFree(argv);layout();ShowWindow(A.window,show);UpdateWindow(A.window);SetFocus(A.canvas);SetTimer(A.window,1,16,NULL);
  ACCEL shortcuts[]={
    {FVIRTKEY|FCONTROL,'N',C_NEW},{FVIRTKEY|FCONTROL,'O',C_OPEN},{FVIRTKEY|FCONTROL,'S',C_SAVE},{FVIRTKEY|FCONTROL|FSHIFT,'S',C_SAVE_AS},
    {FVIRTKEY|FCONTROL,'Z',C_UNDO},{FVIRTKEY|FCONTROL,'Y',C_REDO},{FVIRTKEY|FCONTROL|FSHIFT,'Z',C_REDO},{FVIRTKEY|FCONTROL,'D',C_DUP},{FVIRTKEY|FCONTROL,'A',C_ALL},
    {FVIRTKEY|FCONTROL,'H',C_HOLLOW},{FVIRTKEY|FCONTROL,'I',C_IMPORT_TEX},{FVIRTKEY|FCONTROL|FSHIFT,'I',C_IMPORT_SKY}
  };
  HACCEL accelerators=CreateAcceleratorTableW(shortcuts,(int)(sizeof shortcuts/sizeof shortcuts[0]));
  MSG msg;
  while(GetMessageW(&msg,NULL,0,0)>0) {
    HWND focus=GetFocus();wchar_t cls[32]=L"";GetClassNameW(focus,cls,32);bool edit=!wcscmp(cls,L"Edit");
    bool local_edit=edit&&ctrl()&&(msg.wParam=='A'||msg.wParam=='Z'||msg.wParam=='Y'||msg.wParam=='C'||msg.wParam=='V'||msg.wParam=='X');
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && edit && focus != A.filter) {
      if (GetDlgCtrlID(focus) >= 2300 && GetDlgCtrlID(focus) < 2300 + L_COUNT)
        lighting_apply();
      else if (GetDlgCtrlID(focus) >= 2100)
        advanced_enter(focus);
      else
        apply_properties();
      continue;
    }
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE&&edit){SetFocus(A.canvas);continue;}
    if(local_edit||!TranslateAcceleratorW(A.window,accelerators,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
  }
  CoUninitialize();DestroyAcceleratorTable(accelerators);DeleteObject(A.font);DeleteObject(A.small);DeleteObject(A.bold);DeleteObject(A.title);DeleteObject(A.mono);DeleteObject(A.panel_brush);DeleteObject(A.field_brush);
  return (int)msg.wParam;
}
