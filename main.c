#include "raylib.h"
#include "raymath.h"
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define CS 16
#define WH 24
#define PS 18
#define MAX_CHUNKS 49
#define EDITS 8192
#define TOUCHES 16
#define MAX_VERTS 65000

enum { AIR, GRASS, DIRT, STONE, WOOD, LEAVES, SAND, PLANKS, TABLE };
enum { MAKE_PLANKS, MAKE_STICKS, MAKE_TABLE, MAKE_PICKAXE, RECIPE_COUNT };

typedef struct { int x,y,z; unsigned char block,used; } Edit;
typedef struct { int x,z; bool active; Mesh mesh; } Chunk;
typedef struct {
    Vector3 *v,*n;
    Vector2 *uv;
    unsigned short *ix;
    int vc,ic,vcap,icap;
} Builder;

static Chunk chunks[MAX_CHUNKS];
static Edit edits[EDITS];
static Texture2D atlas;
static Material blockMat;
static int inventory[9] = {0,0,24,8,2,0,0,0,0};
static int sticks=0, selected=0;
static bool hasPickaxe=false, craftOpen=false, help=true;
static const int hotbar[8]={DIRT,GRASS,STONE,WOOD,LEAVES,SAND,PLANKS,TABLE};
static const char *names[9]={"Air","Grass","Dirt","Stone","Wood","Leaves","Sand","Planks","Table"};
static Rectangle slots[8], recipes[4], mobile[4];
static Camera3D camera={0};
static float px=0,pz=0,feet=10,vy=0,yaw=0,pitch=-0.08f;
static bool grounded=false, touchActive[TOUCHES];
static Vector2 touchLast[TOUCHES];
static int centerChunkX=999999,centerChunkZ=999999;
static float mineTimer=0,placeTimer=0;
static int sw=1280,sh=720;
static bool mobileMine=false,mobilePlace=false,mobileJump=false;

static int div_floor(int a,int b){int q=a/b,r=a%b;if(r&&((r<0)!=(b<0)))q--;return q;}
static uint32_t hash2(int x,int z,uint32_t seed){
    uint32_t h=(uint32_t)x*0x8da6b343u^(uint32_t)z*0xd8163841u^seed*0xcb1ab31fu;
    h^=h>>13;h*=0x85ebca6bu;h^=h>>16;h*=0xc2b2ae35u;return h^(h>>16);
}
static float lerp_s(float a,float b,float t){t=t*t*(3-2*t);return a+(b-a)*t;}
static float lattice(int x,int z){return (hash2(x,z,73471)&0xffffff)/8388607.5f-1.0f;}
static float noise2(float x,float z){
    int ix=(int)floorf(x),iz=(int)floorf(z);float fx=x-ix,fz=z-iz;
    return lerp_s(lerp_s(lattice(ix,iz),lattice(ix+1,iz),fx),
                  lerp_s(lattice(ix,iz+1),lattice(ix+1,iz+1),fx),fz);
}
static int height_at(int x,int z){
    float h=8.5f+noise2(x*.035f,z*.035f)*3.5f+noise2(x*.105f+31,z*.105f-17)*1.5f;
    int v=(int)lroundf(h);return v<3?3:v>14?14:v;
}
static int edit_find(int x,int y,int z,bool create){
    uint32_t h=(uint32_t)x*0x9e3779b1u^(uint32_t)y*0x85ebca77u^(uint32_t)z*0xc2b2ae3du;
    h^=h>>15;h*=0x2c1b3c6du;h^=h>>12;
    for(int n=0;n<EDITS;n++){
        int i=(h+(uint32_t)n)&(EDITS-1);
        if(!edits[i].used)return create?i:-1;
        if(edits[i].x==x&&edits[i].y==y&&edits[i].z==z)return i;
    }return -1;
}
static int tree_at(int x,int y,int z){
    int gx=div_floor(x,11),gz=div_floor(z,11);
    for(int cz=gz-1;cz<=gz+1;cz++)for(int cx=gx-1;cx<=gx+1;cx++){
        uint32_t h=hash2(cx,cz,91237);if((h&3u)==0)continue;
        int tx=cx*11+2+(int)((h>>7)%7),tz=cz*11+2+(int)((h>>15)%7);
        int base=height_at(tx,tz)+1;
        if(x==tx&&z==tz&&y>=base&&y<=base+3)return WOOD;
        int dx=abs(x-tx),dz=abs(z-tz),dy=y-(base+3);
        if(dy<0||dy>2||dx>2||dz>2)continue;
        int radius=dy==2?1:2;
        if(dx<=radius&&dz<=radius)return LEAVES;
    }return AIR;
}
static int block_at(int x,int y,int z){
    if(y<0||y>=WH)return AIR;
    int e=edit_find(x,y,z,false);if(e>=0)return edits[e].block;
    int h=height_at(x,z);
    if(y>h)return tree_at(x,y,z);
    if(y==h)return h<=5?SAND:GRASS;
    if(y>=h-3)return h<=5?SAND:DIRT;
    return STONE;
}
static void set_block(int x,int y,int z,int id){
    if(y<0||y>=WH)return;int i=edit_find(x,y,z,true);if(i<0)return;
    edits[i]=(Edit){x,y,z,(unsigned char)id,1};
}
static Color varied(Color c,int amt,uint32_t *r){
    *r^=*r<<13;*r^=*r>>17;*r^=*r<<5;
    int d=(int)(*r%(uint32_t)(amt*2+1))-amt;
    int red=(int)c.r+d,green=(int)c.g+d,blue=(int)c.b+d;
    return (Color){(unsigned char)(red<0?0:red>255?255:red),
                   (unsigned char)(green<0?0:green>255?255:green),
                   (unsigned char)(blue<0?0:blue>255?255:blue),255};
}
static Texture2D make_atlas(void){
    Image im=GenImageColor(64,48,WHITE);
    Color base[12]={
        {75,158,55,255},{115,142,58,255},{130,84,48,255},{118,124,128,255},
        {116,77,43,255},{171,127,76,255},{57,133,50,255},{203,185,112,255},
        {184,133,77,255},{155,112,63,255},{121,82,49,255},{82,54,35,255}};
    for(int t=0;t<12;t++)for(int y=0;y<16;y++)for(int x=0;x<16;x++){
        uint32_t rng=0x91e10da5u^(uint32_t)(t*887+y*53+x*97);
        Color c=varied(base[t],(t==3||t==7)?24:17,&rng);
        if(t==1&&y<4)c=varied((Color){70,151,49,255},12,&rng);
        if(t==4&&x%5==0)c=(Color){86,54,32,255};
        if(t==5){int dx=x-8,dy=y-8,d=dx*dx+dy*dy;if(d<10)c=(Color){205,158,94,255};else if(d<24)c=(Color){133,91,50,255};}
        if(t==6&&(x+y*3)%7==0)c=(Color){34,104,39,255};
        if(t==8&&y%4==0)c=(Color){139,94,52,255};
        if(t==9&&(x<2||y<2))c=(Color){86,139,71,255};
        if(t==10&&y<3)c=(Color){174,129,75,255};
        ImageDrawPixel(&im,(t%4)*16+x,(t/4)*16+y,c);
    }
    Texture2D tx=LoadTextureFromImage(im);SetTextureFilter(tx,TEXTURE_FILTER_POINT);UnloadImage(im);return tx;
}
static int tile_for(int id,int face){
    if(id==GRASS)return face==2?0:face==3?2:1;
    if(id==DIRT)return 2;if(id==STONE)return 3;
    if(id==WOOD)return face==2||face==3?5:4;
    if(id==LEAVES)return 6;if(id==SAND)return 7;if(id==PLANKS)return 8;
    if(id==TABLE)return face==2?9:face==3?11:10;return 3;
}
static void reserve(Builder *b,int v,int ix){
    if(b->vc+v>b->vcap){int c=b->vcap?b->vcap:4096;while(c<b->vc+v)c*=2;if(c>MAX_VERTS)c=MAX_VERTS;
        b->v=realloc(b->v,sizeof(Vector3)*(size_t)c);b->n=realloc(b->n,sizeof(Vector3)*(size_t)c);b->uv=realloc(b->uv,sizeof(Vector2)*(size_t)c);b->vcap=c;}
    if(b->ic+ix>b->icap){int c=b->icap?b->icap:6144;while(c<b->ic+ix)c*=2;b->ix=realloc(b->ix,sizeof(unsigned short)*(size_t)c);b->icap=c;}
}
static void face(Builder *b,Vector3 a,Vector3 c,Vector3 d,Vector3 e,Vector3 normal,int tile){
    if(b->vc+4>=MAX_VERTS)return;reserve(b,4,6);int at=b->vc;
    float u0=(tile%4)/4.0f+.002f,u1=(tile%4+1)/4.0f-.002f;
    float v0=(tile/4)/3.0f+.002f,v1=(tile/4+1)/3.0f-.002f;
    Vector3 p[4]={a,c,d,e};Vector2 uv[4]={{u0,v1},{u1,v1},{u1,v0},{u0,v0}};
    for(int i=0;i<4;i++){b->v[at+i]=p[i];b->n[at+i]=normal;b->uv[at+i]=uv[i];}
    unsigned short ids[6]={(unsigned short)at,(unsigned short)(at+1),(unsigned short)(at+2),(unsigned short)at,(unsigned short)(at+2),(unsigned short)(at+3)};
    memcpy(b->ix+b->ic,ids,sizeof(ids));b->ic+=6;b->vc+=4;
}
static void emit_face(Builder *b,int x,int y,int z,int f,int id){
    Vector3 a,c,d,e,n;
    switch(f){
    case 0:a=(Vector3){x+1,y,z};c=(Vector3){x+1,y+1,z};d=(Vector3){x+1,y+1,z+1};e=(Vector3){x+1,y,z+1};n=(Vector3){1,0,0};break;
    case 1:a=(Vector3){x,y,z};c=(Vector3){x,y,z+1};d=(Vector3){x,y+1,z+1};e=(Vector3){x,y+1,z};n=(Vector3){-1,0,0};break;
    case 2:a=(Vector3){x,y+1,z};c=(Vector3){x,y+1,z+1};d=(Vector3){x+1,y+1,z+1};e=(Vector3){x+1,y+1,z};n=(Vector3){0,1,0};break;
    case 3:a=(Vector3){x,y,z};c=(Vector3){x+1,y,z};d=(Vector3){x+1,y,z+1};e=(Vector3){x,y,z+1};n=(Vector3){0,-1,0};break;
    case 4:a=(Vector3){x,y,z+1};c=(Vector3){x+1,y,z+1};d=(Vector3){x+1,y+1,z+1};e=(Vector3){x,y+1,z+1};n=(Vector3){0,0,1};break;
    default:a=(Vector3){x,y,z};c=(Vector3){x,y+1,z};d=(Vector3){x+1,y+1,z};e=(Vector3){x+1,y,z};n=(Vector3){0,0,-1};break;
    }face(b,a,c,d,e,n,tile_for(id,f));
}
static int bi(int x,int y,int z){return (y*PS+(z+1))*PS+(x+1);}
static void rebuild(Chunk *c){
    if(!c->active)return;if(c->mesh.vertexCount)UnloadMesh(c->mesh);memset(&c->mesh,0,sizeof(Mesh));
    unsigned char *data=calloc((size_t)PS*WH*PS,1);if(!data)return;
    for(int y=0;y<WH;y++)for(int z=-1;z<=CS;z++)for(int x=-1;x<=CS;x++)
        data[bi(x,y,z)]=(unsigned char)block_at(c->x*CS+x,y,c->z*CS+z);
    Builder b={0};
    for(int y=0;y<WH;y++)for(int z=0;z<CS;z++)for(int x=0;x<CS;x++){
        int id=data[bi(x,y,z)];if(!id)continue;
        int nb[6]={data[bi(x+1,y,z)],data[bi(x-1,y,z)],y+1<WH?data[bi(x,y+1,z)]:0,
                   y>0?data[bi(x,y-1,z)]:0,data[bi(x,y,z+1)],data[bi(x,y,z-1)]};
        for(int f=0;f<6;f++)if(!nb[f])emit_face(&b,x,y,z,f,id);
    }
    free(data);
    if(b.vc&&b.ic){
        Mesh m={0};m.vertexCount=b.vc;m.triangleCount=b.ic/3;
        m.vertices=malloc(sizeof(float)*(size_t)b.vc*3);m.normals=malloc(sizeof(float)*(size_t)b.vc*3);
        m.texcoords=malloc(sizeof(float)*(size_t)b.vc*2);m.indices=b.ix;
        for(int i=0;i<b.vc;i++){m.vertices[i*3]=b.v[i].x;m.vertices[i*3+1]=b.v[i].y;m.vertices[i*3+2]=b.v[i].z;
            m.normals[i*3]=b.n[i].x;m.normals[i*3+1]=b.n[i].y;m.normals[i*3+2]=b.n[i].z;
            m.texcoords[i*2]=b.uv[i].x;m.texcoords[i*2+1]=b.uv[i].y;}
        UploadMesh(&m,false);c->mesh=m;b.ix=NULL;
    }
    free(b.v);free(b.n);free(b.uv);free(b.ix);
}
static Chunk *find_chunk(int x,int z){for(int i=0;i<MAX_CHUNKS;i++)if(chunks[i].active&&chunks[i].x==x&&chunks[i].z==z)return &chunks[i];return NULL;}
static void ensure_chunk(int x,int z){
    if(find_chunk(x,z))return;int s=-1;for(int i=0;i<MAX_CHUNKS;i++)if(!chunks[i].active){s=i;break;}
    if(s<0){float worst=-1;for(int i=0;i<MAX_CHUNKS;i++){float dx=chunks[i].x-centerChunkX,dz=chunks[i].z-centerChunkZ,d=dx*dx+dz*dz;if(d>worst){worst=d;s=i;}}
        if(chunks[s].mesh.vertexCount)UnloadMesh(chunks[s].mesh);memset(&chunks[s],0,sizeof(Chunk));}
    chunks[s].x=x;chunks[s].z=z;chunks[s].active=true;rebuild(&chunks[s]);
}
static void update_chunks(void){
    int cx=div_floor((int)floorf(px),CS),cz=div_floor((int)floorf(pz),CS);
    if(cx==centerChunkX&&cz==centerChunkZ)return;centerChunkX=cx;centerChunkZ=cz;
    for(int i=0;i<MAX_CHUNKS;i++)if(chunks[i].active&&(abs(chunks[i].x-cx)>1||abs(chunks[i].z-cz)>1)){
        if(chunks[i].mesh.vertexCount)UnloadMesh(chunks[i].mesh);memset(&chunks[i],0,sizeof(Chunk));}
    for(int z=-1;z<=1;z++)for(int x=-1;x<=1;x++)ensure_chunk(cx+x,cz+z);
}
static void rebuild_edit(int x,int z){
    int cx=div_floor(x,CS),cz=div_floor(z,CS),lx=x-cx*CS,lz=z-cz*CS;Chunk *c=find_chunk(cx,cz);if(c)rebuild(c);
    if(lx==0&&(c=find_chunk(cx-1,cz)))rebuild(c);if(lx==CS-1&&(c=find_chunk(cx+1,cz)))rebuild(c);
    if(lz==0&&(c=find_chunk(cx,cz-1)))rebuild(c);if(lz==CS-1&&(c=find_chunk(cx,cz+1)))rebuild(c);
}
static bool pick_block(Vector3 o,Vector3 dir,int *hx,int *hy,int *hz,int *px0,int *py0,int *pz0){
    dir=Vector3Normalize(dir);int x=(int)floorf(o.x),y=(int)floorf(o.y),z=(int)floorf(o.z);
    int sx=dir.x>=0?1:-1,sy=dir.y>=0?1:-1,sz=dir.z>=0?1:-1;
    float dx=fabsf(dir.x)<1e-5f?1e30f:fabsf(1/dir.x),dy=fabsf(dir.y)<1e-5f?1e30f:fabsf(1/dir.y),dz=fabsf(dir.z)<1e-5f?1e30f:fabsf(1/dir.z);
    float tx=dir.x>=0?(x+1-o.x)*dx:(o.x-x)*dx,ty=dir.y>=0?(y+1-o.y)*dy:(o.y-y)*dy,tz=dir.z>=0?(z+1-o.z)*dz:(o.z-z)*dz;
    int ax=x,ay=y,az=z;float distance=0;
    for(int k=0;k<128&&distance<=6;k++){
        if(block_at(x,y,z)){*hx=x;*hy=y;*hz=z;*px0=ax;*py0=ay;*pz0=az;return true;}
        ax=x;ay=y;az=z;
        if(tx<ty&&tx<tz){x+=sx;distance=tx;tx+=dx;}
        else if(ty<tz){y+=sy;distance=ty;ty+=dy;}
        else{z+=sz;distance=tz;tz+=dz;}
    }return false;
}
static Vector3 forward_dir(void){float cp=cosf(pitch);return Vector3Normalize((Vector3){cosf(yaw)*cp,sinf(pitch),sinf(yaw)*cp});}
static void camera_sync(void){camera.position=(Vector3){px,feet+1.62f,pz};camera.target=Vector3Add(camera.position,forward_dir());camera.up=(Vector3){0,1,0};camera.fovy=74;camera.projection=CAMERA_PERSPECTIVE;}
static bool collision(float x,float y,float z){
    int ax=(int)floorf(x-.22f),bx=(int)floorf(x+.22f),az=(int)floorf(z-.22f),bz=(int)floorf(z+.22f);
    int fy=(int)floorf(y+.12f),hy=(int)floorf(y+1.48f);
    for(int ix=ax;ix<=bx;ix++)for(int iz=az;iz<=bz;iz++)if(block_at(ix,fy,iz)||block_at(ix,hy,iz))return true;return false;
}
static void move_player(float dt,float mx,float mz,bool jump){
    Vector3 f={sinf(yaw),0,cosf(yaw)},r={cosf(yaw),0,-sinf(yaw)};
    Vector3 m=Vector3Add(Vector3Scale(r,mx),Vector3Scale(f,mz));if(Vector3Length(m)>1)m=Vector3Normalize(m);
    float speed=IsKeyDown(KEY_LEFT_SHIFT)?7.0f:4.6f;
    float nx=px+m.x*speed*dt;if(!collision(nx,feet,pz))px=nx;
    float nz=pz+m.z*speed*dt;if(!collision(px,feet,nz))pz=nz;
    if(jump&&grounded){vy=7.2f;grounded=false;}
    vy-=19.5f*dt;float next=feet+vy*dt;
    if(vy<=0){int y=(int)floorf(next);if(block_at((int)floorf(px),y,(int)floorf(pz))){next=y+1;vy=0;grounded=true;}else grounded=false;}
    else if(block_at((int)floorf(px),(int)floorf(next+1.72f),(int)floorf(pz))){next=floorf(next+1.72f)-1.72f;vy=0;}
    feet=next;if(feet<-20){px=pz=0;feet=height_at(0,0)+1;vy=0;}camera_sync();
}
static void mine(void){
    int x,y,z,ax,ay,az;if(!pick_block(camera.position,Vector3Subtract(camera.target,camera.position),&x,&y,&z,&ax,&ay,&az))return;
    int b=block_at(x,y,z);if(b<=AIR||b>TABLE)return;if(inventory[b]<999)inventory[b]++;
    set_block(x,y,z,AIR);rebuild_edit(x,z);
}
static void place(void){
    int b=hotbar[selected];if(b<=AIR||inventory[b]<=0)return;int x,y,z,ax,ay,az;
    if(!pick_block(camera.position,Vector3Subtract(camera.target,camera.position),&x,&y,&z,&ax,&ay,&az)||block_at(ax,ay,az))return;
    float bx=ax+.5f,bz=az+.5f;if(fabsf(bx-px)<.55f&&fabsf(bz-pz)<.55f&&ay<feet+1.8f&&ay+1>feet)return;
    set_block(ax,ay,az,b);inventory[b]--;rebuild_edit(ax,az);
}
static bool craft(int r){
    if(r==MAKE_PLANKS&&inventory[WOOD]>=1){inventory[WOOD]--;inventory[PLANKS]+=4;return true;}
    if(r==MAKE_STICKS&&inventory[PLANKS]>=2){inventory[PLANKS]-=2;sticks+=4;return true;}
    if(r==MAKE_TABLE&&inventory[PLANKS]>=4){inventory[PLANKS]-=4;inventory[TABLE]++;return true;}
    if(r==MAKE_PICKAXE&&inventory[PLANKS]>=3&&sticks>=2&&!hasPickaxe){inventory[PLANKS]-=3;sticks-=2;hasPickaxe=true;return true;}
    return false;
}
static Rectangle panel_rect(void){return (Rectangle){(sw-390)*.5f,(sh-350)*.5f,390,350};}
static Rectangle mobile_rect(int i){
    if(i==0)return (Rectangle){sw-194,sh-166,82,58};if(i==1)return (Rectangle){sw-102,sh-166,82,58};
    if(i==2)return (Rectangle){sw-102,sh-96,82,58};return (Rectangle){sw-194,sh-96,82,58};
}
static void update_rects(void){
    float w=fminf(51,(sw-28)/8.0f),gap=4,total=w*8+gap*7,x=(sw-total)*.5f,y=sh-65;
    for(int i=0;i<8;i++)slots[i]=(Rectangle){x+i*(w+gap),y,w,w};
    Rectangle p=panel_rect();for(int i=0;i<4;i++)recipes[i]=(Rectangle){p.x+18,p.y+64+i*62,p.width-36,53};
    for(int i=0;i<4;i++)mobile[i]=mobile_rect(i);
}
static void toggle_craft(void){
    craftOpen=!craftOpen;
#if !defined(PLATFORM_ANDROID)
    if(craftOpen)EnableCursor();else DisableCursor();
#endif
}
static void ui_tap(float x,float y){
    if(craftOpen){for(int i=0;i<4;i++)if(CheckCollisionPointRec((Vector2){x,y},recipes[i])){craft(i);return;}
        Rectangle p=panel_rect(),c={p.x+p.width-44,p.y+10,34,30};if(CheckCollisionPointRec((Vector2){x,y},c))toggle_craft();return;}
    for(int i=0;i<8;i++)if(CheckCollisionPointRec((Vector2){x,y},slots[i])){selected=i;return;}
    if(CheckCollisionPointRec((Vector2){x,y},mobile[3])){toggle_craft();return;}
    if(CheckCollisionPointRec((Vector2){x,y},mobile[0])){mine();return;}
    if(CheckCollisionPointRec((Vector2){x,y},mobile[1])){place();return;}
    if(CheckCollisionPointRec((Vector2){x,y},mobile[2])){if(grounded)vy=7.2f;}
}
static void draw_hud(void){
    DrawRectangle(0,0,sw,64,Fade((Color){10,16,27,255},.68f));
    DrawText("BLOCKBOUND",20,13,22,(Color){215,242,255,255});
    DrawText("ENDLESS WILDS  |  SURVIVAL SANDBOX",22,39,10,(Color){130,167,186,255});
    char coords[100];snprintf(coords,sizeof(coords),"X %d   Z %d   %s",(int)floorf(px),(int)floorf(pz),hasPickaxe?"WOOD PICKAXE":"NO TOOL");
    DrawText(coords,sw-270,24,12,(Color){175,210,221,255});
    int cx=sw/2,cy=sh/2;Color cross=(Color){250,255,255,230};
    DrawLine(cx-8,cy,cx-3,cy,cross);DrawLine(cx+3,cy,cx+8,cy,cross);DrawLine(cx,cy-8,cx,cy-3,cross);DrawLine(cx,cy+3,cx,cy+8,cross);
    for(int i=0;i<8;i++){Rectangle r=slots[i];bool sel=i==selected;
        DrawRectangleRounded(r,.15f,5,sel?(Color){87,167,173,235}:(Color){16,27,39,220});
        DrawRectangleRoundedLines(r,.15f,5,sel?(Color){174,247,224,255}:(Color){88,119,134,210});
        DrawText(names[hotbar[i]],r.x+3,r.y+7,8,WHITE);char n[10];snprintf(n,sizeof(n),"%d",inventory[hotbar[i]]);
        DrawText(n,r.x+4,r.y+r.height-15,11,(Color){222,238,238,255});}
#if defined(PLATFORM_ANDROID)
    if(!craftOpen){for(int i=0;i<4;i++){DrawRectangleRounded(mobile[i],.22f,6,(Color){23,40,53,195});DrawRectangleRoundedLines(mobile[i],.22f,6,(Color){127,189,194,230});}
        DrawText("MINE",mobile[0].x+20,mobile[0].y+20,12,WHITE);DrawText("PLACE",mobile[1].x+18,mobile[1].y+20,12,WHITE);
        DrawText("JUMP",mobile[2].x+20,mobile[2].y+20,12,WHITE);DrawText("CRAFT",mobile[3].x+16,mobile[3].y+20,12,WHITE);
        DrawCircleLines(94,sh-126,55,(Color){120,182,191,190});DrawCircleLines(94,sh-126,23,(Color){120,182,191,120});DrawText("MOVE",66,sh-131,10,(Color){210,235,238,220});}
#else
    if(help&&!craftOpen){DrawRectangle(16,sh-104,515,29,Fade((Color){8,15,23,255},.7f));DrawText("WASD MOVE  |  SPACE JUMP  |  LMB MINE  |  RMB PLACE  |  E CRAFT",24,sh-96,10,(Color){197,216,221,255});}
#endif
    if(craftOpen){Rectangle p=panel_rect();DrawRectangle(0,0,sw,sh,Fade(BLACK,.58f));DrawRectangleRounded(p,.06f,8,(Color){18,29,43,250});DrawRectangleRoundedLines(p,.06f,8,(Color){76,135,148,255});
        DrawText("CRAFTING & INVENTORY",p.x+18,p.y+16,18,(Color){222,248,242,255});DrawText("Gather logs, make planks, then craft tools.",p.x+19,p.y+42,10,(Color){146,183,189,255});
        const char *labels[4]={"4 PLANKS  <-  1 WOOD LOG","4 STICKS  <-  2 PLANKS","CRAFTING TABLE  <-  4 PLANKS","WOOD PICKAXE  <-  3 PLANKS + 2 STICKS"};
        for(int i=0;i<4;i++){bool ok=i==0?inventory[WOOD]>=1:i==1?inventory[PLANKS]>=2:i==2?inventory[PLANKS]>=4:inventory[PLANKS]>=3&&sticks>=2&&!hasPickaxe;
            DrawRectangleRounded(recipes[i],.12f,6,ok?(Color){44,94,82,255}:(Color){35,46,59,255});DrawRectangleRoundedLines(recipes[i],.12f,6,(Color){77,112,125,255});DrawText(labels[i],recipes[i].x+12,recipes[i].y+18,12,WHITE);}
        char inv[200];snprintf(inv,sizeof(inv),"WOOD %d   PLANKS %d   STICKS %d   PICKAXE %s",inventory[WOOD],inventory[PLANKS],sticks,hasPickaxe?"YES":"NO");
        DrawText(inv,p.x+18,p.y+p.height-25,10,(Color){205,225,225,255});DrawText("TAP A RECIPE  |  E / ESC TO CLOSE",p.x+18,p.y+p.height+8,9,(Color){168,200,205,255});}
}
static void draw_world(void){
    BeginMode3D(camera);for(int i=0;i<MAX_CHUNKS;i++)if(chunks[i].active&&chunks[i].mesh.vertexCount){
        DrawMesh(chunks[i].mesh,blockMat,MatrixTranslate((float)(chunks[i].x*CS),0,(float)(chunks[i].z*CS)));}
    EndMode3D();
}
static void cleanup(void){for(int i=0;i<MAX_CHUNKS;i++)if(chunks[i].active&&chunks[i].mesh.vertexCount)UnloadMesh(chunks[i].mesh);if(atlas.id)UnloadTexture(atlas);}
int main(void){
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);InitWindow(1280,720,"BLOCKBOUND - Endless Wilds");SetTargetFPS(60);
#if !defined(PLATFORM_ANDROID)
    DisableCursor();
#endif
    atlas=make_atlas();blockMat=LoadMaterialDefault();blockMat.maps[MATERIAL_MAP_DIFFUSE].texture=atlas;
    feet=height_at(0,0)+1;camera.position=(Vector3){0,feet+1.62f,0};camera.target=(Vector3){0,feet+1.62f,1};camera.up=(Vector3){0,1,0};camera.fovy=74;camera.projection=CAMERA_PERSPECTIVE;
    sw=GetScreenWidth();sh=GetScreenHeight();update_rects();update_chunks();
    while(!WindowShouldClose()){
        float dt=GetFrameTime();if(dt>.05f)dt=.05f;sw=GetScreenWidth();sh=GetScreenHeight();update_rects();
        if(IsKeyPressed(KEY_E)||IsKeyPressed(KEY_I))toggle_craft();if(IsKeyPressed(KEY_ESCAPE)&&craftOpen)toggle_craft();if(IsKeyPressed(KEY_F1))help=!help;
        if(IsKeyPressed(KEY_ONE))selected=0;if(IsKeyPressed(KEY_TWO))selected=1;if(IsKeyPressed(KEY_THREE))selected=2;if(IsKeyPressed(KEY_FOUR))selected=3;
        if(IsKeyPressed(KEY_FIVE))selected=4;if(IsKeyPressed(KEY_SIX))selected=5;if(IsKeyPressed(KEY_SEVEN))selected=6;if(IsKeyPressed(KEY_EIGHT))selected=7;
        float wheel=GetMouseWheelMove();if(wheel)selected=(selected+(wheel>0?7:1))%8;
        float mx=(float)IsKeyDown(KEY_D)-(float)IsKeyDown(KEY_A),mz=(float)IsKeyDown(KEY_W)-(float)IsKeyDown(KEY_S);
        bool jump=IsKeyDown(KEY_SPACE);
#if defined(PLATFORM_ANDROID)
        mobileMine=mobilePlace=mobileJump=false;bool seen[TOUCHES]={0};int count=GetTouchPointCount();
        for(int i=0;i<count;i++){int id=GetTouchPointId(i);if(id<0||id>=TOUCHES)continue;seen[id]=true;Vector2 p=GetTouchPosition(i);bool fresh=!touchActive[id];if(fresh)ui_tap(p.x,p.y);
            bool m=CheckCollisionPointRec(p,mobile[0]),pl=CheckCollisionPointRec(p,mobile[1]),j=CheckCollisionPointRec(p,mobile[2]),cr=CheckCollisionPointRec(p,mobile[3]);
            if(m)mobileMine=true;else if(pl)mobilePlace=true;else if(j)mobileJump=true;
            else if(!craftOpen&&p.x<sw*.34f&&p.y>sh*.54f){mx+=(p.x-94)/60; mz+=(sh-126-p.y)/60;}
            else if(!craftOpen&&p.x>sw*.38f&&p.y<sh-190&&!fresh){Vector2 delta=Vector2Subtract(p,touchLast[id]);yaw+=delta.x*.006f;pitch-=delta.y*.0055f;}
            touchLast[id]=p;touchActive[id]=true;}
        for(int i=0;i<TOUCHES;i++)if(!seen[i])touchActive[i]=false;jump=jump||mobileJump;
        mineTimer-=dt;placeTimer-=dt;if(mobileMine&&mineTimer<=0){mine();mineTimer=.28f;}if(mobilePlace&&placeTimer<=0){place();placeTimer=.22f;}
#else
        if(!craftOpen){Vector2 md=GetMouseDelta();yaw+=md.x*.0025f;pitch-=md.y*.0025f;}
        else if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){Vector2 p=GetMousePosition();ui_tap(p.x,p.y);}
        if(!craftOpen&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){bool slot=false;Vector2 p=GetMousePosition();for(int i=0;i<8;i++)if(CheckCollisionPointRec(p,slots[i])){selected=i;slot=true;}if(!slot)mine();}
        if(!craftOpen&&IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))place();
#endif
        if(pitch>1.42f)pitch=1.42f;if(pitch< -1.42f)pitch=-1.42f;
        move_player(dt,mx,mz,jump);update_chunks();
        BeginDrawing();ClearBackground((Color){113,174,210,255});draw_world();draw_hud();EndDrawing();
    }
    cleanup();CloseWindow();return 0;
}

#if defined(_WIN32)
#include <windows.h>
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR commandLine, int showCommand)
{
    (void)instance;
    (void)previous;
    (void)commandLine;
    (void)showCommand;
    return main();
}
#endif
