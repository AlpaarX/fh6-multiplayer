/* World-to-screen from the native camera's view and four far-frustum corners.
 * No FOV convention or screen aspect ratio is guessed. Matrices are row-major. */
#pragma once
#include <math.h>
static int player_project(const float view[16],const float far_corners[16],const float world[3],float result[2])
{
    for(unsigned i=0;i<16;i++)if(!isfinite(view[i]) || !isfinite(far_corners[i]))return 0;
    for(unsigned i=0;i<3;i++) {
        float norm=0;for(unsigned j=0;j<3;j++)norm+=view[i*4+j]*view[i*4+j];
        if(fabsf(norm-1)>.03f || fabsf(view[i*4+3])>.001f)return 0;
        for(unsigned k=0;k<i;k++) { float dot=0;for(unsigned j=0;j<3;j++)dot+=view[i*4+j]*view[k*4+j];if(fabsf(dot)>.03f)return 0; }
    }
    if(fabsf(view[15]-1)>.001f)return 0;
    float lo[2]={1000,1000},hi[2]={-1000,-1000};
    for(unsigned c=0;c<4;c++) {
        float p[3]={view[12],view[13],view[14]};
        if(fabsf(far_corners[c*4+3]-1)>.001f)return 0;
        for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)p[i]+=far_corners[c*4+j]*view[j*4+i];
        if(p[2]<100 || p[2]>1000000)return 0;
        for(unsigned i=0;i<2;i++) { float ratio=p[i]/p[2];if(ratio<lo[i])lo[i]=ratio;if(ratio>hi[i])hi[i]=ratio; }
    }
    if(hi[0]-lo[0]<.05f || hi[1]-lo[1]<.05f || hi[0]-lo[0]>8 || hi[1]-lo[1]>8)return 0;
    float p[3]={view[12],view[13],view[14]};
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++) { if(!isfinite(world[j]))return 0;p[i]+=world[j]*view[j*4+i]; }
    if(p[2]<.2f || p[0]*p[0]+p[1]*p[1]+p[2]*p[2]>250*250)return 0;
    float x=(p[0]/p[2]-lo[0])/(hi[0]-lo[0]),y=1-(p[1]/p[2]-lo[1])/(hi[1]-lo[1]);
    if(!isfinite(x) || !isfinite(y) || x<0 || x>1 || y<0 || y>1)return 0;
    result[0]=x;result[1]=y;return 1;
}
