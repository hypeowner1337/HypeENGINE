#include "model.h"
#include "view.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif

static FILE *test_tempfile(void)
{
#ifdef _WIN32
  /* Legacy msvcrt tmpfile() uses the drive root, not the user's temp directory. */
  wchar_t dir[MAX_PATH],path[MAX_PATH];
  if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"pmp",0,path))return NULL;
  HANDLE h=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,NULL,CREATE_ALWAYS,
                      FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
  if(h==INVALID_HANDLE_VALUE){DeleteFileW(path);return NULL;}
  int fd=_open_osfhandle((intptr_t)h,_O_RDWR|_O_BINARY);
  if(fd<0){CloseHandle(h);return NULL;}
  FILE *f=_fdopen(fd,"w+b");if(!f)_close(fd);return f;
#else
  return tmpfile();
#endif
}

static unsigned passed,failed;
#define CHECK(name,expr) do { if(expr){passed++;printf("PASS: %s\n",name);}else{failed++;fprintf(stderr,"FAIL: %s (line %d)\n",name,__LINE__);} } while(0)
static const char *minimal="PANELKA_MAP 1\nspawn 1 \"Player\" 0 0 0 0\nend\n";
static bool read_bytes(const void *data,size_t size,Level *l,LevelError *e)
{
  FILE *f=test_tempfile();if(!f)return false;
  bool ok=fwrite(data,1,size,f)==size;rewind(f);if(ok)ok=level_read(f,l,e);fclose(f);return ok;
}
static bool read_text(const char *s,Level *l,LevelError *e){return read_bytes(s,strlen(s),l,e);}
static bool equal_level(const Level *a,const Level *b)
{
  return !strcmp(a->name,b->name)&&!strcmp(a->objective,b->objective)&&a->fog_density==b->fog_density&&
    a->kill_y==b->kill_y&&a->legacy_objectives==b->legacy_objectives&&a->brush_count==b->brush_count&&
    a->entity_count==b->entity_count&&a->surface_count==b->surface_count&&
    (!a->brush_count||!memcmp(a->brushes,b->brushes,(size_t)a->brush_count*sizeof *a->brushes))&&
    (!a->entity_count||!memcmp(a->entities,b->entities,(size_t)a->entity_count*sizeof *a->entities))&&
    (!a->surface_count||!memcmp(a->surfaces,b->surfaces,(size_t)a->surface_count*sizeof *a->surfaces));
}
static bool roundtrip(const Level *a,Level *b)
{
  FILE *f=test_tempfile();LevelError e;if(!f)return false;bool ok=level_write(f,a,&e);rewind(f);
  if(ok)ok=level_read(f,b,&e);
  fclose(f);return ok&&equal_level(a,b);
}
static void parser_tests(const char *legacy_path)
{
  Level l;level_init(&l);LevelError e;
  CHECK("minimal map and optional empty route",read_text(minimal,&l,&e)&&l.entity_count==1);
  CHECK("loaded IDs advance allocation",l.next_id==2);
  CHECK("version rejected",!read_text("PANELKA_MAP 99\nend\n",&l,&e));
  CHECK("failed load is transactional",l.entity_count==1&&l.entities[0].id==1);
  CHECK("missing end rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0\n",&l,&e));
  CHECK("duplicate IDs rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0\nlight 1 \"L\" 0 3 0 1 1 1 8 0 0 0\nend\n",&l,&e));
  CHECK("second spawn rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0\nspawn 2 \"Q\" 0 0 0 0\nend\n",&l,&e));
  CHECK("missing spawn rejected",!read_text("PANELKA_MAP 1\nend\n",&l,&e));
  CHECK("unknown records rejected",!read_text("PANELKA_MAP 1\nfuture_thing 1\nend\n",&l,&e)&&e.line==2);
  CHECK("extra fields rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0 9\nend\n",&l,&e));
  CHECK("trailing records rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0\nend\nname \"oops\"\n",&l,&e));
  CHECK("duplicate metadata rejected",!read_text("PANELKA_MAP 1\nname \"a\"\nname \"b\"\nspawn 1 \"P\" 0 0 0 0\nend\n",&l,&e));
  CHECK("unterminated quote rejected",!read_text("PANELKA_MAP 1\nname \"unfinished\nend\n",&l,&e));
  CHECK("invalid escape rejected",!read_text("PANELKA_MAP 1\nname \"bad\\x\"\nend\n",&l,&e));
  CHECK("NUL input rejected",!read_bytes("PANELKA_MAP 1\n\0end\n",sizeof "PANELKA_MAP 1\n\0end\n"-1,&l,&e));
  CHECK("NaN rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" nan 0 0 0\nend\n",&l,&e));
  CHECK("float overflow rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 1e99 0 0 0\nend\n",&l,&e));
  CHECK("ID overflow rejected",!read_text("PANELKA_MAP 1\nspawn 4294967296 \"P\" 0 0 0 0\nend\n",&l,&e));
  CHECK("negative IDs rejected",!read_text("PANELKA_MAP 1\nspawn -1 \"P\" 0 0 0 0\nend\n",&l,&e));
  CHECK("out of world coordinates rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"P\" 9000 0 0 0\nend\n",&l,&e));
  CHECK("invalid UTF-8 rejected",!read_text("PANELKA_MAP 1\nspawn 1 \"\xc0\xaf\" 0 0 0 0\nend\n",&l,&e));
  CHECK("UTF-8 BOM, CRLF and comment accepted",read_text("\xef\xbb\xbfPANELKA_MAP 1\r\n# comment\r\nspawn 1 \"Игрок #1\" 0 0 0 0 # inline\r\nend\r\n",&l,&e));
  CHECK("escaped quoted UTF-8 text accepted",read_text("PANELKA_MAP 1\nname \"Тест \\\"А\\\"\"\nspawn 1 \"P\" 0 0 0 0\nwaypoint 2 \"W\" 0 0 -2 0 \"First\\r\\nSecond\\tline \\\\ path\"\nend\n",&l,&e));
  Level r;level_init(&r);CHECK("CRLF and escapes roundtrip losslessly",roundtrip(&l,&r));level_free(&r);
  char *big=malloc(6000);memset(big,'x',5999);big[5999]=0;
  CHECK("oversized lines rejected",!read_text(big,&l,&e));free(big);
  float f;
  CHECK("locale-independent decimal parser",level_parse_float("-1.25e+2",&f)&&f==-125);
  CHECK("fraction syntax supported",level_parse_float(".5",&f)&&f==0.5f);
  CHECK("hex / infinity / comma rejected",!level_parse_float("0x1p2",&f)&&!level_parse_float("inf",&f)&&!level_parse_float("1,25",&f));
  CHECK("empty and malformed exponent rejected",!level_parse_float("",&f)&&!level_parse_float("1e+",&f));
  level_free(&l);level_init(&l);
  CHECK("original map loads",level_load(legacy_path,&l,&e));
  CHECK("original map completely externalised",l.brush_count==1881&&l.entity_count==100&&l.surface_count==7430);
  level_init(&r);CHECK("full original geometry/entities/details bit-exact roundtrip",roundtrip(&l,&r));level_free(&r);
  CHECK("deep clone preserves all fields",level_clone(&r,&l,true)&&equal_level(&l,&r));level_free(&r);
  LevelBrush saved=l.brushes[0];l.brushes[0].fine=0;CHECK("zero subdivision rejected",!level_validate(&l,&e));l.brushes[0]=saved;
  l.brushes[0].tex[0]=65000;CHECK("unknown material rejected",!level_validate(&l,&e));l.brushes[0]=saved;
  l.brushes[0].min[0]=l.brushes[0].max[0];CHECK("degenerate brush rejected",!level_validate(&l,&e));l.brushes[0]=saved;
  l.surfaces[0].v[0].uv[0]=2;CHECK("detail atlas bounds checked",!level_validate(&l,&e));
  l.next_id=0x7fffffffu;CHECK("ID exhaustion fails without adding invalid objects",level_add_brush(&l)==NULL&&level_add_entity(&l,LE_LIGHT)==NULL);
  level_free(&l);
  level_init(&l);level_add_entity(&l,LE_SPAWN);LevelBrush *huge=level_add_brush(&l);
  memcpy(huge->min,(float[3]){-8192,-8192,-8192},sizeof huge->min);memcpy(huge->max,(float[3]){8192,8192,8192},sizeof huge->max);
  CHECK("huge tessellation rejected before meshing",!level_validate(&l,&e));level_free(&l);
  level_init(&l);level_add_entity(&l,LE_SPAWN);
  for(int i=0;i<30;i++){LevelBrush *b=level_add_brush(&l);memcpy(b->min,(float[3]){-104,-1,-224},sizeof b->min);memcpy(b->max,(float[3]){168,0,88},sizeof b->max);b->hidden=1;}
  CHECK("collision grid overflow rejected before allocation/fill",!level_validate(&l,&e));level_free(&l);
}

static void model_tests(void)
{
  EdDocument d;ed_init(&d);CHECK("new level has spawn and editable floor",ed_new_level(&d)&&d.level.brush_count==1&&d.level.entity_count==1);
  uint32_t floor=d.level.brushes[0].id,spawn=d.level.entities[0].id;ed_mark_saved(&d);CHECK("clean revision after save",!ed_dirty(&d));
  ed_select(&d,floor,false);float old=d.level.brushes[0].min[0];
  CHECK("drag begins with undo snapshot",ed_begin(&d));
  ed_translate(&d,(float[3]){1,0,0});ed_translate(&d,(float[3]){2,0,0});
  CHECK("drag updates derive from start, not previous event",d.level.brushes[0].min[0]==old+2);
  ed_commit(&d);CHECK("drag is exactly one dirty undo step",d.undo_count==1&&ed_dirty(&d));
  CHECK("undo restores saved revision",ed_undo(&d)&&d.level.brushes[0].min[0]==old&&!ed_dirty(&d));
  CHECK("redo restores transform",ed_redo(&d)&&d.level.brushes[0].min[0]==old+2&&ed_dirty(&d));
  ed_begin(&d);ed_translate(&d,(float[3]){10,0,0});ed_cancel(&d);
  CHECK("cancel restores original geometry and revision",d.level.brushes[0].min[0]==old+2&&d.undo_count==1);
  ed_begin(&d);ed_commit(&d);CHECK("no-op drag makes no history entry",d.undo_count==1);
  CHECK("grid snaps both signs",ed_snap(&d,0.37f)==0.25f&&ed_snap(&d,-0.37f)==-0.25f);
  d.snap=false;CHECK("snap can be disabled",ed_snap(&d,0.37f)==0.37f);d.snap=true;
  ed_begin(&d);float lo[3]={0,0,0},hi[3]={24,0.5f,24};ed_resize(&d,lo,hi);ed_commit(&d);
  CHECK("scaling updates all three brush bounds",d.level.brushes[0].min[0]==0&&d.level.brushes[0].max[0]==24&&d.level.brushes[0].max[1]==0.5f);
  CHECK("duplicate has a stable unique ID",ed_duplicate(&d)&&d.level.brush_count==2&&d.selected_count==1&&d.selected[0]!=floor);
  uint32_t clone=d.selected[0];CHECK("duplicate can be deleted and restored",ed_delete(&d)&&!ed_brush(&d,clone)&&ed_undo(&d)&&ed_brush(&d,clone));
  ed_select(&d,spawn,false);CHECK("unique spawn cannot be deleted or duplicated",!ed_delete(&d)&&!ed_duplicate(&d));
  CHECK("second spawn cannot be created",!ed_make_entity(&d,LE_SPAWN,(float[3]){0,0,0}));
  int before=d.level.brush_count;
  CHECK("room preset creates floor, ceiling, walls and actual doorway",ed_make_room(&d,(float[3]){-6,0,-6},(float[3]){6,4,6},0.25f,false)&&d.level.brush_count==before+8&&d.selected_count==8);
  CHECK("whole room is a single undoable operation",ed_undo(&d)&&d.level.brush_count==before&&ed_redo(&d)&&d.level.brush_count==before+8);
  before=d.level.brush_count;
  CHECK("corridor is genuinely open-ended",ed_make_room(&d,(float[3]){-2,0,-6},(float[3]){2,3,6},0.25f,true)&&d.level.brush_count==before+4);
  LevelSurface *detail=level_add_surface(&d.level);LevelSurface *pointer=detail;
  if(detail){for(int j=0;j<4;j++){detail->v[j].normal[1]=1;for(int k=0;k<4;k++)detail->v[j].color[k]=1;}}
  ed_nudge(&d,(float[3]){1,0,0});ed_undo(&d);ed_redo(&d);
  CHECK("undo/redo preserves immutable legacy detail buffer",d.level.surface_count==1&&d.level.surfaces==pointer);
  for(int i=0;i<ED_HISTORY+12;i++)ed_nudge(&d,(float[3]){0.25f,0,0});
  CHECK("undo history is bounded",d.undo_count==ED_HISTORY);
  ed_undo(&d);ed_nudge(&d,(float[3]){0,0.25f,0});CHECK("new edit invalidates redo branch",d.redo_count==0&&!ed_redo(&d));
  ed_select(&d,floor,false);ed_select(&d,clone,true);CHECK("Ctrl-style multi-selection",d.selected_count==2);ed_select(&d,clone,true);CHECK("Ctrl toggles a selected object off",d.selected_count==1);
  ed_free(&d);
  ed_init(&d);ed_new_level(&d);
  ed_make_entity(&d,LE_CHECKPOINT,(float[3]){0,0,-2});uint32_t cp1=d.selected[0];
  ed_make_entity(&d,LE_CHECKPOINT,(float[3]){0,0,-4});
  ed_make_entity(&d,LE_WAYPOINT,(float[3]){0,0,-4});uint32_t waypoint=d.selected[0];ed_entity(&d,waypoint)->leg=2;
  ed_select(&d,cp1,false);ed_delete(&d);
  CHECK("checkpoint deletion remaps later waypoint legs",ed_entity(&d,waypoint)->leg==1);
  LevelError e;CHECK("checkpoint remap remains a valid map",level_validate(&d.level,&e));
  ed_undo(&d);CHECK("undo restores waypoint references",ed_entity(&d,waypoint)->leg==2);
  ed_select(&d,cp1,false);ed_duplicate(&d);
  CHECK("checkpoint duplication preserves route references",ed_entity(&d,waypoint)->leg==3&&level_validate(&d.level,&e));
  uint64_t revision=d.revision;
  CHECK("failed editor load preserves document and history",!ed_load(&d,"this-map-does-not-exist.pmap",&e)&&d.revision==revision&&ed_entity(&d,waypoint));
  ed_free(&d);
}
static void view_tests(void)
{
  EdView v={.type=ED_TOP,.x=0,.y=0,.width=800,.height=600,.half_height=10};
  float sx,sy,z,o[3],d[3],p[3];
  CHECK("orthographic projection centers origin",ev_project(&v,(float[3]){0,0,0},&sx,&sy,&z)&&fabsf(sx-400)<0.001f&&fabsf(sy-300)<0.001f);
  CHECK("top view north is screen up",ev_project(&v,(float[3]){0,0,-1},&sx,&sy,NULL)&&sy<300);
  ev_ray(&v,400,300,o,d);CHECK("top ray points down Y",d[1]==-1&&d[0]==0&&d[2]==0);
  CHECK("orthographic screen-to-world plane",ev_plane(&v,430,270,(float[3]){0,0,0},(float[3]){0,1,0},p)&&fabsf(p[0]-1)<0.001f&&fabsf(p[2]+1)<0.001f);
  CHECK("ray intersects AABB",ev_box_ray((float[3]){0,0,3},(float[3]){0,0,-1},(float[3]){-1,-1,-1},(float[3]){1,1,1},&z)&&z==2);
  CHECK("parallel ray outside box misses",!ev_box_ray((float[3]){2,0,3},(float[3]){0,0,-1},(float[3]){-1,-1,-1},(float[3]){1,1,1},&z));
  v.type=ED_PERSPECTIVE;v.eye[2]=5;
  CHECK("perspective projection uses same -Z forward convention as game",ev_project(&v,(float[3]){0,0,0},&sx,&sy,&z)&&sx==400&&sy==300&&z==5);
  CHECK("behind-camera points not pickable",!ev_project(&v,(float[3]){0,0,6},&sx,&sy,NULL));
  EdDocument doc;ed_init(&doc);ed_new_level(&doc);v.type=ED_TOP;v.eye[2]=0;
  CHECK("viewport picking returns stable object ID",ev_pick(&v,&doc,400,300,false)==doc.level.brushes[0].id);
  ed_free(&doc);
}
int main(int argc,char **argv)
{
  if(argc!=2)return 2;
  parser_tests(argv[1]);model_tests();view_tests();
  printf("format/editor/view checks: %u passed, %u failed\n",passed,failed);
  return failed?1:0;
}
