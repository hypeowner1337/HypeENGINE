#include "level.h"
#include "lighting.h"
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv)
{
  if(argc<3||(!strcmp(argv[1],"roundtrip")&&argc<4)) {
    fprintf(stderr,"usage: maptool info|validate <file.pmap> | roundtrip <input> <output>\n");return 2;
  }
  if(strcmp(argv[1],"validate")&&strcmp(argv[1],"info")&&strcmp(argv[1],"roundtrip"))return 2;
  Level l;level_init(&l);LevelError e;
  if(!level_load(argv[2],&l,&e)) {
    char msg[320];level_error_text(&e,msg,sizeof msg);fprintf(stderr,"MAP ERROR: %s\n",msg);level_free(&l);return 1;
  }
  printf("PMAP 1/2/3/4: %s\n%d brushes, %d entities, %d legacy detail quads\n",l.name,l.brush_count,l.entity_count,l.surface_count);
  printf("%d displacement grids; %d imported textures; sky: %s\n",l.displacement_count,l.texture_count,l.sky[0]?l.sky:"procedural fog");
  printf("Lighting: %s\n", lighting_state(&l));
  for(int type=0;type<LE_TYPE_COUNT;type++) {
    int count=0;for(int i=0;i<l.entity_count;i++)count+=l.entities[i].type==type;
    printf("  %-12s %d\n",level_entity_name(type),count);
  }
  if(!strcmp(argv[1],"roundtrip")&&!level_save(argv[3],&l,&e)) {
    fprintf(stderr,"WRITE ERROR: %s\n",e.message);level_free(&l);return 1;
  }
  puts("Schema and collision-grid budget OK. For mesh/game checks: panelka-host --map <file> inspect");
  level_free(&l);return 0;
}
