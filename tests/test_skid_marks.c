#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "world/skid_marks.h"

int main(int argc,char **argv)
{
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);
    float atlas[8];assert(fread(atlas,sizeof(atlas),1,f)==1);
    for(unsigned wheel=0;wheel<4;wheel++) {
        SkidTrailRecord record;SkidVertex vertices[2];SkidGeometry geometry;
        assert(fread(&record,sizeof(record),1,f)==1);
        assert(fread(vertices,sizeof(vertices),1,f)==1);
        assert(skid_geometry_decode(&record,vertices,atlas,&geometry));
        NativeSkidCommand command;
        assert(skid_native_command(&geometry,41,wheel,1,&command));
        assert(command.slot==41 && command.wheel==wheel && command.reset==1);
        assert(!memcmp(command.edges[0],vertices[0].position,12));
        assert(!memcmp(command.edges[1],vertices[1].position,12));
        assert(command.color==vertices[0].color && command.material==0);
        for(unsigned i=0;i<sizeof(command.reserved);i++)assert(!command.reserved[i]);
        for(unsigned i=0;i<sizeof(command.tail);i++)assert(!command.tail[i]);
        assert(!skid_native_command(&geometry,42,wheel,1,&command));
        assert(!skid_native_command(&geometry,0,4,1,&command));
        assert(!skid_native_command(&geometry,0,wheel,2,&command));
        SkidGeometry bad=geometry;bad.normal[0]=NAN;assert(!skid_geometry_valid(&bad));
        bad=geometry;bad.material=4;assert(!skid_geometry_valid(&bad));
        bad=geometry;bad.layer=256;assert(!skid_geometry_valid(&bad));
        bad=geometry;bad.edges[0][0]+=100;assert(!skid_geometry_valid(&bad));
        bad=geometry;memcpy(bad.edges[0],bad.edges[1],12);assert(!skid_geometry_valid(&bad));
        vertices[0].u+=.01f;assert(!skid_geometry_decode(&record,vertices,atlas,&geometry));
        vertices[0].u-=.01f;vertices[1].normal[0]+=.01f;
        assert(!skid_geometry_decode(&record,vertices,atlas,&geometry));
    }
    assert(fgetc(f)==EOF);fclose(f);
    puts("SKID_CAPTURE_DECODE_NATIVE_PAYLOAD_AND_INVALID_GEOMETRY=PASS");
    return 0;
}
