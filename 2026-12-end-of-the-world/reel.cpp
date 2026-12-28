// A 30 second film drawn with nothing but code characters.
// One pool of glyphs plays every part: the IDE, the sun, the sea, the moon, the city, the globe, the heart.
// The text on every surface is this very file.
//   g++ -O3 -march=native -ffast-math -std=c++17 -pthread reel.cpp -o reel
//   python3 make_atlas.py              once, writes assets.bin
//   ./reel still 4.5 out.ppm            one frame
//   ./reel video 0 1792 2 > frames.rgb  frames [a,b) at 60 fps, 2 motion-blur samples, rgb24 1080x1920
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
using std::vector; using std::string;
const int W=1080,H=1920,FPS=60,FRAMES=1792; const float DUR=FRAMES/float(FPS),PI=3.14159265f;
const float FOC=960/std::tan(25*PI/180); // 50 degree vertical field of view

struct V { float x=0,y=0,z=0; };
static V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static V operator*(V a,float s){return {a.x*s,a.y*s,a.z*s};}
static V operator*(V a,V b){return {a.x*b.x,a.y*b.y,a.z*b.z};}
static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V norm(V a){return a*(1/std::sqrt(dot(a,a)+1e-12f));}
static V mix(V a,V b,float t){return a*(1-t)+b*t;}
static float mix(float a,float b,float t){return a+(b-a)*t;}
static float sat(float x){return x<0?0:x>1?1:x;}
static float ss(float a,float b,float x){x=sat((x-a)/(b-a));return x*x*(3-2*x);}
static float hash(uint32_t n){n=(n^61)^(n>>16);n*=9;n^=n>>4;n*=0x27d4eb2d;n^=n>>15;return (n&0xffffff)/16777216.f;}
static float noise(float x,float y,float z){ int i=std::floor(x),j=std::floor(y),k=std::floor(z); float u=x-i,v=y-j,w=z-k; u*=u*(3-2*u);v*=v*(3-2*v);w*=w*(3-2*w);
  auto h=[](int a,int b,int c){return hash(a*73856093u^b*19349663u^c*83492791u);}; float r=0; for(int q=0;q<8;q++) r+=h(i+(q&1),j+(q>>1&1),k+(q>>2))*((q&1)?u:1-u)*((q&2)?v:1-v)*((q&4)?w:1-w); return r; }
static float fbm(V p){ return noise(p.x,p.y,p.z)*.55f+noise(p.x*2.1f,p.y*2.1f,p.z*2.1f)*.3f+noise(p.x*4.3f,p.y*4.3f,p.z*4.3f)*.15f; }
static V hex(int c,float k=1){ auto f=[&](int s){return k*std::pow(((c>>s)&255)/255.f,2.2f);}; return {f(16),f(8),f(0)}; }
static V rotY(V p,float a){ float c=std::cos(a),s=std::sin(a); return {c*p.x+s*p.z,p.y,c*p.z-s*p.x}; }
static V rotX(V p,float a){ float c=std::cos(a),s=std::sin(a); return {p.x,c*p.y-s*p.z,s*p.y+c*p.z}; }
static V rotZ(V p,float a){ float c=std::cos(a),s=std::sin(a); return {c*p.x-s*p.y,s*p.x+c*p.y,p.z}; }

// ---------- glyphs ----------
enum { SOLID=127, GLOW=128 };
struct G { V p,u,v,c; float a=0; int ch=' '; };  // centre, half axes, colour, alpha
const int GW=128,GH=256; static vector<uint8_t> atlas[8]; static float env_[FRAMES];
static void loadAssets(){ FILE*f=fopen("assets.bin","rb"); if(!f){fprintf(stderr,"run make_atlas.py first\n");exit(1);} atlas[0].resize(95*GW*GH); size_t n=fread(atlas[0].data(),1,atlas[0].size(),f)+fread(env_,4,FRAMES,f); fclose(f); if(n!=atlas[0].size()+FRAMES) exit(1);
  for(int m=1;m<8;m++){ int w=GW>>m,h=GH>>m; atlas[m].resize(95*w*h); for(int g=0;g<95;g++) for(int y=0;y<h;y++) for(int x=0;x<w;x++){ const uint8_t*s=&atlas[m-1][g*w*h*4+(y*2)*w*2+x*2]; atlas[m][(g*h+y)*w+x]=(s[0]+s[1]+s[w*2]+s[w*2+1]+2)/4; } } }
static float env(float t){ int i=int(t*FPS+FRAMES)%FRAMES; return env_[i]; }

struct Img { vector<float> d; Img():d(W*H*3){} };
static void draw(Img&im,const G&g){
  if(g.p.z<.4f||g.a<.004f||g.ch==' ') return; float a=g.a; if(g.ch<SOLID) a*=ss(.5f,2.2f,g.p.z);
  float k=FOC/g.p.z,cx=W/2+k*g.p.x,cy=H/2-k*g.p.y; float px=g.p.x/g.p.z,py=g.p.y/g.p.z;
  float ux=k*(g.u.x-px*g.u.z),uy=-k*(g.u.y-py*g.u.z),vx=k*(g.v.x-px*g.v.z),vy=-k*(g.v.y-py*g.v.z);
  float det=ux*vy-uy*vx; float ex=std::fabs(ux)+std::fabs(vx),ey=std::fabs(uy)+std::fabs(vy);
  if(ex<.45f&&ey<.45f){ ex=ey=.5f; } else if(std::fabs(det)<.12f) return;
  int x0=std::max(0.f,cx-ex),x1=std::min(W-1.f,cx+ex+1),y0=std::max(0.f,cy-ey),y1=std::min(H-1.f,cy+ey+1); if(x0>x1||y0>y1) return;
  float id=1/det,A=vy*id,Bb=-vx*id,C=-uy*id,D=ux*id;
  int m=0; const uint8_t*tx=nullptr; int w=0,h=0; float sharp=1;
  if(g.ch<SOLID){ float r=GW/(2*std::sqrt(ux*ux+uy*uy)+.01f); float r2=GH/(2*std::sqrt(vx*vx+vy*vy)+.01f); r=std::min(std::max(r,r2),std::min(r,r2)*2.5f); while(m<7&&r>1.45f){m++;r*=.5f;} w=GW>>m;h=GH>>m; tx=&atlas[m][(g.ch-32)*w*h]; sharp=std::max(1.f,.9f/r); }
  float cr=g.c.x,cg=g.c.y,cb=g.c.z;
  for(int y=y0;y<=y1;y++){ float dy=y+.5f-cy; float*o=&im.d[(y*W+x0)*3]; for(int x=x0;x<=x1;x++,o+=3){ float dx=x+.5f-cx; float s=A*dx+Bb*dy,t=C*dx+D*dy; float al;
      if(g.ch==GLOW){ float q=s*s+t*t; if(q>=1) continue; q=1-q; al=q*q*q; }
      else { if(s<-1||s>1||t<-1||t>1) continue;
        if(!tx) al=1; else { float fx=(s*.5f+.5f)*w-.5f,fy=(.5f-t*.5f)*h-.5f; int ix=int(fx+1)-1,iy=int(fy+1)-1; float wx=fx-ix,wy=fy-iy; int xa=ix<0?0:ix,xb=ix+1>=w?w-1:ix+1,ya=iy<0?0:iy,yb=iy+1>=h?h-1:iy+1;
          al=((tx[ya*w+xa]*(1-wx)+tx[ya*w+xb]*wx)*(1-wy)+(tx[yb*w+xa]*(1-wx)+tx[yb*w+xb]*wx)*wy)*(1/255.f); if(sharp>1) al=sat((al-.5f)*sharp+.5f); } if(al<.004f) continue; }
      al*=a; o[0]+=(cr-o[0])*al; o[1]+=(cg-o[1])*al; o[2]+=(cb-o[2])*al; } }
}

// ---------- text sources ----------
static string code; // this file, without line breaks
static vector<V> codeCol;
const int KW=0xC678DD,STR=0x98C379,NUM=0xE5A15B,FN=0x61AFEF,PUN=0x7F8AA3,TXT=0xD7DCE6,COM=0x5C6B82;
static void loadCode(){ FILE*f=fopen("reel.cpp","rb"); if(!f) exit(1); int c; bool sp=true; while((c=fgetc(f))!=EOF){ if(c<=32||c>126){ if(!sp) code+=' '; sp=true; } else { code+=char(c); sp=false; } } fclose(f);
  codeCol.resize(code.size()); static const char*kw[]={"static","float","int","const","return","for","if","else","while","struct","auto","void","vector","string","bool"};
  for(size_t i=0;i<code.size();){ if(isalpha(code[i])||code[i]=='_'){ size_t j=i; while(j<code.size()&&(isalnum(code[j])||code[j]=='_')) j++; string s=code.substr(i,j-i); int k=code[j]=='('?FN:TXT; for(auto q:kw) if(s==q) k=KW; while(i<j) codeCol[i++]=hex(k); }
    else if(code[i]=='"'){ size_t j=code.find('"',i+1); if(j==string::npos||j-i>60) j=i; while(i<=j) codeCol[i++]=hex(STR); } else { codeCol[i]=hex(isdigit(code[i])?NUM:PUN); i++; } } }

// ---------- camera ----------
struct Cam { V p; float yaw=0,pitch=0,roll=0; };
static V view(const Cam&c,V p){ return rotZ(rotX(rotY(p-c.p,-c.yaw),c.pitch),c.roll); }
static V viewD(const Cam&c,V d){ return rotZ(rotX(rotY(d,-c.yaw),c.pitch),c.roll); }

// ---------- the pool ----------
const int N=38000; static int NS; const int NR=3000; // sphere glyphs, ray/meteor glyphs, the rest is ground, water, city...
struct Sph { V d,e,n; }; // direction, east, north
static vector<Sph> layoutSphere(int rows){ vector<Sph> o; float dl=PI/rows,adv=dl/1.85f; for(int r=0;r<rows;r++){ float la=PI/2-(r+.5f)*dl,c=std::cos(la); int n=std::max(3,int(2*PI*c/adv)); for(int i=0;i<n;i++){ float lo=2*PI*i/n; o.push_back({{c*std::sin(lo),std::sin(la),-c*std::cos(lo)},{std::cos(lo),0,std::sin(lo)},{-std::sin(la)*std::sin(lo),std::cos(la),std::sin(la)*std::cos(lo)}}); } } return o; }
static vector<Sph> ball,globe; const int BR=58,GR=84;

// world map, one character per 5 degrees; # is land
static const char*MAP[36]={
"                                                                        ",
"                       ##########                                       ",
"             ### ##   ###########           ##        ####              ",
"     ####  #######  # ##########      #    ##  ###################### # ",
"  ################## # ########    # ###  ############################# ",
"  ################ #   #####      ## ### ##############################  ",
"   ## ###########   ##  ##       #  ## ###########################  ##  ",
"         ##########  ###          # ##############################  #   ",
"          #############          ## ############################### #   ",
"          ###########  #          ################################ #    ",
"          ############            ### # ## ### ################## ##    ",
"           ##########             ##  # ########################  #     ",
"            #######               #######  ##################### #      ",
"             ### #               ########## ####  ##############        ",
"              ## ##              ############### ###  #### ####         ",
"               ####              ############## ###   ###  ### #        ",
"                 ###             ################     ##   #   #        ",
"                  # #####         ##############      #   ## #          ",
"                    #######           ##########          #  ## #       ",
"                    #########          #######            ## ## ###     ",
"                    ##########         #######             #     ####   ",
"                    ##########         #######               #    ##    ",
"                     ########          ####### #             ## # #     ",
"                      #######          ###### ##           ########     ",
"                      ######           #####  #           ##########    ",
"                      #####             ####              ##########    ",
"                      ####              ###               ###  #####    ",
"                      ###                                       ##   #  ",
"                      ##                                         #  ##  ",
"                      ##                                            #   ",
"                      ###                                               ",
"                                                                        ",
"                      ##          ###############   ##################  ",
"        ###    ###########   ########################################## ",
"   #################################################################### ",
"########################################################################"};

static V SUNC,SUNP; // sun/moon centre in the current frame
static float SUNR=7.6f,NIGHT; 
static float sunY(float t){ return t<11.05f? mix(9.5f,-9.f,ss(5.6f,9.6f,t)) : mix(-9.f,11.5f,ss(11.05f,13.2f,t)); }
static float K(float t){ return NIGHT; }

static G flat(const Cam&c,V p,V u,V v,V col,float a,int ch){ G g; g.p=view(c,p); g.u=viewD(c,u); g.v=viewD(c,v); g.c=col; g.a=a; g.ch=ch; return g; }

// the sun (day) and the moon (night) share one ball of text
static G poseBall(const Cam&c,int i,float t){ const Sph&s=ball[i]; float a=t*.22f; V d=rotY(s.d,a),e=rotY(s.e,a),n=rotY(s.n,a); float R=SUNR,w=R*PI/BR; V p=SUNC+d*R; float f=-dot(d,norm(p-c.p)); float vis=ss(.02f,.22f,f); if(t>5.6f&&t<13.7f) vis*=ss(-.9f,.4f,p.y); int k=(i*1)%code.size(); int ch=code[k]; if(ch==' ') ch='.';
  float q=fbm(s.d*3.2f+V{0,t*.25f,0}); float shine=1+1.0f*ss(4.0f,4.5f,t)*(1-ss(5.4f,6.5f,t))+.5f*env(t);
  V day=mix(hex(0xFF4A0A,1.3f),hex(0xFFC24A,2.6f),ss(.3f,.66f,q))*(.45f+.75f*f)*shine; day=mix(day,hex(0xFF3A14,1.6f)*(.4f+.7f*f),ss(6.5f,8.5f,t)*.8f);
  float cr=fbm(s.d*2.3f+V{7,2,5}); V moon=V{.80f,.88f,1.05f}*((.16f+1.5f*ss(.36f,.62f,cr))*(.35f+.65f*f));
  return flat(c,p,e*(w*.27f),n*(w*.54f),mix(day,moon,NIGHT),vis,ch); }

static V rayDir(float a){ return {std::cos(a),std::sin(a),0}; }
static G poseRay(const Cam&c,int i,float t){ // light rays by day, falling semicolons by night
  if(t<6.6f){ int line=i/25,j=i%25; float a=line*2.399963f,sp=.10f+.12f*hash(line); float s=std::fmod(hash(line*7)+t*sp,1.f); float r=SUNR*(1.12f+s*1.5f)+j*.42f; V d=rayDir(a); float al=ss(0,.15f,s)*(1-ss(.55f,1,s))*(.35f+.65f*ss(3.9f,4.5f,t))*(1-ss(5.8f,6.8f,t));
    V n={-d.y,d.x,0}; if(d.x<0){} return flat(c,SUNC+d*r,d*.2f,n*.4f,hex(0xFFB347,1.5f),al*.8f,code[(line*37+j)%code.size()]); }
  if(i>=1200||t<11.55f){ float a=(hash(i*3+1)-.5f)*70,h=1+62*hash(i*7+5); return flat(c,{a,h,88},{.17f,0,0},{0,.34f,0},hex(0xA9C4FF,1.0f),ss(6.6f,8.2f,t)*(.15f+.85f*std::pow(noise(i*1.7f,t*1.3f,0),2.f)),"01.*;+"[i%6]); }
  int m=i/30,j=i%30; float T=1.5f+hash(m)*1.3f,ph=hash(m*3+1); float s=std::fmod(t/T+ph,1.f); int cyc=int(t/T+ph); float x=(hash(m*7919+cyc*104729+17)-.5f)*50; if(std::fabs(x)<9) x+=x>0?8:-8; float y=30-s*42; V d=norm(V{.5f,1,0}); V p=V{x-s*20+8,y,36+hash(m*5)*14}+d*(j*.46f); float al=ss(11.6f,12.4f,t)*std::pow(1-j/30.f,1.6f)*(p.y>0?1:0);
  return flat(c,p,{.21f,0,0},{0,.42f,0},j==0?V{4,3.6f,3}:mix(hex(0xFFC98A,1.6f),hex(0x4A6BFF,.9f),j/30.f),al,j==0?';':code[(m*53+j)%code.size()]); }

const int COLS=130;
static G poseGround(const Cam&c,int i,float t){ int col=i%COLS,row=i/COLS; float pz=.62f,scroll=t*2.6f; int sh=std::floor(scroll/pz); float z=3+(row+1-(scroll/pz-sh))*pz; int line=row+sh; float x=(col-COLS/2+.5f)*.30f;
  int indent=int(hash(line*7+3)*4)*3,ln=20+hash(line*13+1)*95; int k=(line*131+col)%code.size(); int cc=col-10; int ch=(cc<indent||cc>indent+ln)?' ':code[k];
  float y=1.3f*(noise(x*.13f,line*pz*.12f,1)-.5f)*ss(3,14,std::fabs(x)+z*.25f); float g=std::exp(-x*x/(10+z*1.6f))*(.4f+1.1f*ss(5,45,z)); V col3=codeCol[k]*(.22f+.25f*env(t))+hex(0xFF8A2A,1.7f)*g*(1+.8f*ss(4,4.5f,t)); col3=col3*(.22f+.78f*ss(4,17,z));
  return flat(c,{x,y,z},{.15f,0,0},{0,.10f,.29f},col3,ss(0,1.5f,z-3)*(1-ss(52,95,z)),ch); }

static float waveY(float x,float z,float t,float&foam,V&push){ float calm=1-ss(10.7f,11.8f,t)*.72f; float y=calm*(.50f*std::sin(z*.42f+t*1.7f+x*.10f)+.32f*std::sin(z*.77f-x*.35f+t*2.3f)+.18f*std::sin(x*.9f+z*.3f-t*2.0f)); foam=ss(.55f,.95f,y); push={0,0,0};
  float zr=mix(62,1.f,ss(8.7f,10.75f,t)),A=8.5f*ss(8.7f,9.9f,t)*(1-ss(10.55f,11.1f,t)); if(A>0){ float d=(z-zr)/(2.3f+.05f*zr); float g=std::exp(-d*d*(d<0?1.9f:.45f)); float h=A*g*(1+.10f*std::cos(x*.30f)); y+=h; float cr=ss(.72f,1.f,g); push.z=-cr*cr*A*.42f; push.y=-cr*cr*cr*A*.10f; foam=std::max(foam*.6f,cr); } return y; }
static G poseSea(const Cam&c,int i,float t){ int col=i%COLS,row=i/COLS; float z=2.2f+row*.27f*(1+row*.0042f),x=(col-COLS/2+.5f)*(.26f+row*.0011f); float foam; V ps; float y=waveY(x,z,t,foam,ps); int k=(row*131+col+int(t*5+hash(row)*9))%code.size(); int ch=code[k]; if(ch==' ') ch='~';
  float refl=std::exp(-x*x/(1.2f+z*z*.012f)); float sp=noise(x*1.1f,z*.9f-t*1.5f,t*1.1f); V deep=mix(hex(0x0B5CC8,.55f),hex(0x0A2A7A,.6f),NIGHT),hi=mix(hex(0x22D3FF,1.1f),hex(0x4F8DFF,.9f),NIGHT); V cc=mix(deep,hi,ss(-.5f,.9f,y+(sp-.5f)*.8f)); cc=mix(cc,V{.85f,1.35f,1.6f},foam*(.30f+.70f*sp));
  V lt=mix(hex(0xFF5A1E,2.2f),V{.9f,1.15f,1.7f},NIGHT); float up=ss(-7,-2,SUNC.y); cc=cc+lt*(refl*up*ss(.42f,.72f,sp)*(1-foam*.6f)); float s=.13f*(1+.002f*row+.35f*foam);
  float sand=ss(10.9f,11.6f,t)*(1-ss(4.5f,8.5f,z+1.1f*std::sin(x*.7f+t*1.2f))); cc=mix(cc,hex(0xE8C68A,.55f),sand); if(sand>.5f) ch=(k%3)?'.':':';
  return flat(c,V{x,y,z}+ps,{s,0,0},{0,s*1.5f,s*1.35f},cc,(1-ss(50,95,z)*.8f),ch); }

struct CityG { V p,u,v; V c; int ch; }; static vector<CityG> town;
static void buildCity(int n){ uint32_t h=1; for(int bz=0;bz<18&&(int)town.size()<n;bz++) for(int q=0;q<8;q++){ int bx=(q/2+1)*(q%2?1:-1); float x=bx*2.75f+(bx>0?-.55f:.55f),z=5+bz*2.75f,w=.95f; float ht=1.4f+7.5f*std::pow(hash(h++*77+5),1.7f); float s=.25f; int tint=int(hash(h*31)*4); V base=hex(tint==0?0x61AFEF:tint==1?0xC678DD:tint==2?0x56D4C4:0x7AA2F7,.55f);
      auto put=[&](V p,V u,V v,float br){ int k=(town.size()*1)%code.size(); int ch=code[k]; bool lit=hash(town.size()*91+7)<.20f; if(ch==' ') ch=lit?'#':'|'; town.push_back({p,u*(s*.5f),v*(s*.95f),lit?hex(0xFFC66A,2.1f):base*br,ch}); };
      int nx=2*w/s,ny=ht/(s*1.9f); for(int r=0;r<ny;r++) for(int a=0;a<nx;a++){ float o=-w+(a+.5f)*s,y=(r+.5f)*s*1.9f; put({x+o,y,z-w},{1,0,0},{0,1,0},1); put({x+(bx>0?-w:w),y,z+o},{0,0,bx>0?-1.f:1.f},{0,1,0},.7f); }
      for(int r=0;r<nx/2;r++) for(int a=0;a<nx;a++) put({x-w+(a+.5f)*s,ny*s*1.9f,z-w+(r+.5f)*s*2},{1,0,0},{0,0,1},1.7f); } 
  while((int)town.size()<n){ int i=town.size(); int a=i%9; float z=2+(i/9)*.42f; if(z>58) { town.push_back({{0,-50,0},{},{},{},' '}); continue; } bool m=a==4; town.push_back({{(a-4)*.27f,0,std::fmod(z,58.f)},{.13f,0,0},{0,0,.2f},m?hex(0xFFC66A,1.3f):hex(0x3E4C66),m?'|':code[i%code.size()]}); } }
static G poseCity(const Cam&c,int i,float t){ const CityG&g=town[i]; float d=g.p.z; V tw=g.c*(g.c.x>1?.65f+.6f*noise(i*.37f,t*1.5f,0):1); return flat(c,g.p,g.u,g.v,tw,1-ss(35,62,d)*.8f,g.ch); }

// globe: map texture, cracks between shards, then the shards fly
static V seeds[26]; static vector<uint8_t> gSeed; static vector<float> gEdge; static vector<uint8_t> gLand;
static void buildGlobe(){ for(int i=0;i<26;i++){ float z=1-2*(i+.5f)/26,a=i*2.39996f+hash(i)*1.2f,r=std::sqrt(1-z*z); seeds[i]=norm({r*std::cos(a),z+.25f*(hash(i*9)-.5f),r*std::sin(a)}); }
  for(auto&s:globe){ V d=norm(s.d+(V{fbm(s.d*5),fbm(s.d*5+V{9,0,0}),fbm(s.d*5+V{0,9,0})}+V{-.5f,-.5f,-.5f})*.45f); float b=-2,b2=-2; int k=0; for(int i=0;i<26;i++){ float q=dot(d,seeds[i]); if(q>b){b2=b;b=q;k=i;} else b2=std::max(b2,q); } gSeed.push_back(k); gEdge.push_back(b-b2); float la=std::asin(s.d.y),lo=std::atan2(s.d.x,-s.d.z); int y=std::clamp(int((.5f-la/PI)*36),0,35),x=std::clamp(int((lo/(2*PI)+.5f)*72),0,71); gLand.push_back(x<(int)strlen(MAP[y])&&MAP[y][x]=='#'); } }
const float TB=19.45f;
static G poseGlobe(const Cam&c,int i,float t){ V o={0,0,15}; float R=3.55f; int n=globe.size();
  if(i<n){ const Sph&s=globe[i]; float ro=-1.9f+(t-17)*.42f; V d=rotY(s.d,ro),e=rotY(s.e,ro),v=rotY(s.n,ro); float w=R*PI/GR; float ex=t>TB?1-std::exp(-(t-TB)*1.7f):0; float f0=0; V p=d*R; V sd=rotY(seeds[gSeed[i]],ro);
    if(ex>0){ float a=ex*(1.2f+hash(gSeed[i]*5)*1.5f); V l=p-sd*R; l=rotX(rotY(l,a),a*.7f); e=rotX(rotY(e,a),a*.7f); v=rotX(rotY(v,a),a*.7f); d=rotX(rotY(d,a),a*.7f); p=sd*(R+ex*(4.5f+4*hash(gSeed[i]*3)))+l; } p=p+o;
    f0=-dot(d,norm(p-c.p)); float vis=ex>0?.30f+.70f*ss(-.1f,.3f,f0):ss(.0f,.2f,f0); bool L=gLand[i]; float q=noise(s.d.x*9,s.d.y*9,s.d.z*9); int k=i%code.size(); int ch=L?code[k]:(k%4?'.':'~'); if(L&&ch==' ') ch='#';
    V col=L?mix(hex(0x3DDC84,.9f),hex(0xB9F27C,1.1f),q):hex(0x2F7BFF,.75f); col=col*(.25f+.95f*sat(f0+.15f)); float red=ss(17.85f,18.3f,t); col=mix(col,(L?hex(0xFF6A3C,1.0f):hex(0x8A1530,.8f))*(.3f+.8f*sat(f0+.15f)),red*.8f);
    float cw=.13f*ss(17.9f,19.4f,t); float crk=red*(1-ss(cw*.45f,cw+.012f,gEdge[i])); col=mix(col,V{4.2f,1.7f,.35f},sat(crk)); return flat(c,p,e*(w*.27f),v*(w*.54f),col,vis,ch); }
  int j=i-n; float h=hash(j*3+1),g=hash(j*5+2); // stars, then sparks thrown out by the blast
  if(j<2600){ V d=norm({hash(j)*2-1,hash(j*7+3)*2-1,h*2-1}); float ex=t>TB?(t-TB):0; float r=ex>0?(.5f+g*2.5f)+ex*(3+16*g*h):.3f; V p=o+d*r; return flat(c,p,{.05f,0,0},{0,.1f,0},mix(V{4,2.2f,.6f},hex(0xFF3A14,1.6f),sat(ex*1.2f)),ex>0?1-ss(.7f,1.5f,ex):0,code[j%code.size()]); }
  V p={(h-.5f)*44,(g-.5f)*66,40+hash(j)*20}; return flat(c,p,{.11f,0,0},{0,.22f,0},hex(0x7AA2F7,.5f),(j%9==0)?.35f+.5f*noise(j,t*2,0):0,"01;{}<>/*"[j%9]); }

struct Hrt { V p; float rho; }; static vector<Hrt> heart; struct Fig { float x,y; int who; }; static vector<Fig> figs;
static float capsule(float x,float y,float ax,float ay,float bx,float by){ float dx=bx-ax,dy=by-ay; float h=sat(((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy)); return std::hypot(x-ax-dx*h,y-ay-dy*h); }
static void buildHeart(){ float s=.105f; auto F=[](float x,float y){ float a=x*x+y*y-1; return a*a*a-x*x*y*y*y; };
  for(float y=1.3f;y>-1.15f;y-=s*.52f) for(float x=-1.25f;x<1.25f;x+=s*.285f){ if(F(x,y)>0) continue; float lo=.02f,hi=1; for(int q=0;q<18;q++){ float m=(lo+hi)/2; if(F(x/m,y/m)>0) lo=m; else hi=m; } float z=.62f*std::sqrt(std::max(0.f,1-hi*hi)); heart.push_back({{x,y,-z},hi}); }
  for(int w=0;w<2;w++) for(float y=2.05f;y>0;y-=.074f) for(float x=-.6f;x<.6f;x+=.040f){ float m=w?-1:1,X=x*m; bool in=std::hypot(X-.03f,y-1.80f)<.185f||capsule(X,y,0,1.42f,0,.95f)<.17f-.02f*y+.03f||capsule(X,y,-.06f,.9f,-.13f,.04f)<.082f||capsule(X,y,.06f,.9f,.13f,.04f)<.082f; in|=w?capsule(X,y,.02f,1.45f,-.17f,.85f)<.062f:(capsule(X,y,.06f,1.42f,.36f,1.22f)<.062f||capsule(X,y,.36f,1.22f,.50f,1.42f)<.055f); if(w) in|=capsule(X,y,-.12f,1.85f,-.17f,1.45f)<.10f; if(in) figs.push_back({x,y,w}); } }
const float TH=24.3f;
static float beat(float t){ float p=std::fmod(t-20.95f+8.8f,.88f)/.88f; return std::exp(-p*7)+.6f*std::exp(-std::fabs(p-.28f)*14); }
static G poseHeart(const Cam&c,int i,float t){ int n=heart.size(),m=figs.size(); V o={0,2.0f,15};
  if(i<n){ const Hrt&h=heart[i]; float s=2.45f*(1+.055f*beat(t)*(1-ss(TH,TH+.6f,t))); V p=h.p*s; float zig=.16f*(std::fabs(std::fmod(h.p.y*3.1f+9,1.f)-.5f)*4-1)*.7f; int side=h.p.x>zig?1:-1; float open=ss(TH,TH+1.1f,t); float yaw=.30f*std::sin((t-21)*.95f)*(1-open); V u={1,0,0},v={0,1,0};
    float rim=std::fabs(h.p.x-zig); V col=mix(hex(0xFF2A4D,1.45f),hex(0xB00828,1.0f),h.rho*h.rho); col=col*(.72f+.45f*noise(h.p.x*3,h.p.y*3,t*.6f)+.35f*beat(t)*(1-open)); if(rim<.035f+.03f*open) col=mix(col,V{4,1.9f,1.3f},ss(TH-.1f,TH+.15f,t)*(1-ss(TH+.6f,TH+1.6f,t)*.7f)); col=mix(col,hex(0x5B6478,.75f),ss(TH+.7f,TH+2.2f,t)*.75f);
    float a=-side*open*.26f; p=rotZ(p+V{0,2.6f,0},a)+V{side*open*.25f,-2.6f,0}; u=rotZ(u,a); v=rotZ(v,a); float fs=TH+1.05f+1.0f*sat((h.p.y+1.1f)/2.3f)+.35f*hash(i),fl=std::max(0.f,t-fs); p.y-=fl*fl*5.5f; p.x+=fl*(hash(i*3)-.5f)*1.6f; p=rotY(p,yaw); u=rotY(u,yaw);
    int k=(i*1)%code.size(); int ch=code[k]; if(ch==' ') ch=(k&1)?'3':'<'; return flat(c,o+p,u*(.105f*.142f*s),v*(.105f*.284f*s),col,1-ss(.55f,1.0f,fl),ch); }
  i-=n; if(i<m){ const Fig&f=figs[i]; float s=1.28f; float walk=ss(22.0f,26,t); V p={f.x*s+(f.who?1.35f+walk*.75f:-1.35f),f.y*s,0}; V col=f.who?hex(0xFF9AD5,1.0f):hex(0x7FD3FF,1.0f); float al=1; if(f.who){ float ds=24.5f+1.5f*sat(1-(f.y/2.05f))*.0f+1.3f*sat(.5f+f.x*.5f*-1+.35f*(hash(i)-.5f)),q=std::max(0.f,t-ds); p.x+=q*q*1.6f+q*.5f; p.y+=q*(.4f+hash(i*7)*1.3f); p.z-=q*hash(i*5)*2; al=1-ss(.35f,1.1f,q); col=col*(1+1.2f*ss(0,.2f,q)); } else if(f.y>1.5f) p.y-=ss(24.6f,25.6f,t)*.05f*(f.y>1.6f?1:0);
    return flat(c,V{0,-5.0f,14.5f}+p,{.027f,0,0},{0,.054f,0},col,al*ss(20.9f,21.8f,t),code[(i*7)%code.size()]==' '?'0':code[(i*7)%code.size()]); }
  i-=m; if(i<220){ return flat(c,{(i%110-55)*.082f,-5.03f-.16f*(i/110),14.5f},{.04f,0,0},{0,.08f,0},hex(COM,1.0f),ss(21,22,t)*(i<110?1:.5f),i<110?'_':code[i]); }
  i-=220; int col=i%64,row=i/64; float sp=1.2f+2.2f*hash(col*17),y=std::fmod(row*.9f+hash(col)*50-t*sp+400,60.f)-30; float fr=noise(col*3.1f,y*.12f+t*.4f,2); return flat(c,{(col-31.5f)*.75f,y,34},{.2f,0,0},{0,.4f,0},hex(0x8A2B4A,.42f),row<66?ss(.45f,.8f,fr)*.75f:0,code[(col*97+row)%code.size()]); }

struct Word { string s; float t0,t1,x,y,adv; int col; float glow; int fx; };
struct Title { string s; float y,adv; int col; };
enum { PLAIN,ONSUN,SHINE,BOB,RUSH,SLAM,ONHEART };
static vector<Word> WORDS; static vector<Title> TITLES; static string firstLine; // all text comes from words.txt
static void loadWords(){ FILE*f=fopen("words.txt","rb"); if(!f){ fprintf(stderr,"words.txt is missing\n"); exit(1); } char b[256],s[64],fx[16]; static const char*FX[]={"PLAIN","ONSUN","SHINE","BOB","RUSH","SLAM","ONHEART"};
  while(fgets(b,256,f)){ b[strcspn(b,"\r\n")]=0; Word w; Title t; int col,at=0; if(!strncmp(b,"line ",5)) firstLine=string(b+5).substr(0,16); else if(sscanf(b,"title %f %f %x %n",&t.y,&t.adv,(unsigned*)&t.col,&at)==3&&at){ t.s=b+at; TITLES.push_back(t); }
    else if(sscanf(b,"word %63s %f %f %f %f %f %x %f %15s",s,&w.t0,&w.t1,&w.x,&w.y,&w.adv,(unsigned*)&col,&w.glow,fx)==9){ w.s=s; w.col=col; w.fx=0; for(int i=0;i<7;i++) if(!strcmp(fx,FX[i])) w.fx=i; WORDS.push_back(w); } } fclose(f); }

// ---------- the IDE ----------
struct Cell { float x,y; V c; int ch; float on; }; static vector<Cell> ide; const float IZ=20.588f,CW=.365f; static int caretBase; static float caretX,caretY;
static const float TYPE[17]={.30f,.38f,.46f,1.50f,1.58f,1.66f,1.74f,1.80f,1.83f,1.87f,1.91f,1.95f,1.98f,2.03f,2.08f,2.13f,0};
static void addText(const char*s,float x,float y,int col,float k=1){ for(;*s;s++,x+=CW) if(*s!=' ') ide.push_back({x,y,hex(col,k),*s,-1}); }
static void buildIde(){ float x0=-4.15f,y0=6.05f,lh=.92f; auto Y=[&](int l){return y0-(l-1)*lh;};
  for(int l=1;l<=10;l++){ char b[8]; snprintf(b,8,"%2d",l); addText(b,-5.05f,Y(l),l==6?TXT:COM,l==6?1:.7f); }
  addText("# made_of_characters.py",x0,Y(1),COM,1.2f); addText("import",x0,Y(2),KW); addText("world, you, me",x0+7*CW,Y(2),TXT);
  addText("love",x0,Y(4),TXT); addText("=",x0+5*CW,Y(4),PUN); addText("you",x0+7*CW,Y(4),TXT); addText(".",x0+10*CW,Y(4),PUN); addText("loves",x0+11*CW,Y(4),FN); addText("(",x0+16*CW,Y(4),PUN); addText("me",x0+17*CW,Y(4),TXT); addText(")",x0+19*CW,Y(4),PUN);
  addText("print",x0,Y(6),FN,1.3f); addText("(",x0+5*CW,Y(6),PUN); addText("\"",x0+6*CW,Y(6),STR,1.3f); caretX=x0+7*CW; caretY=Y(6);
  const string&L=firstLine; for(int i=0;i<(int)L.size();i++) ide.push_back({x0+(7+i)*CW,Y(6),hex(STR,1.7f),L[i],TYPE[i]});
  addText("# TODO: fix heart",x0,Y(8),COM); addText("# TODO: move on",x0,Y(9),COM);
  addText("made_of_characters.py",-4.0f,7.55f,TXT,.8f);
  addText("TERMINAL",-4.95f,-3.75f,COM,1.3f); addText(">>>",-4.95f,-4.85f,STR); addText("you.loves(me)",-4.95f+4*CW,-4.85f,TXT); addText("False",-4.95f,-5.75f,0xE06C75,1.2f); addText(">>>",-4.95f,-6.65f,STR); addText("main*   Python 3.13    Ln 6",-4.95f,-8.44f,0x14100C); }
static float ideCam(float t){ return t<10?ss(0,2.3f,t)*2.2f:0; } // slow push in
static V ideP(float x,float y,float z,float t){ float q=ideCam(t); return {x-(-.6f)*q*.25f,y-1.4f*q*.45f,z-q*1.5f}; }
static float delT(int i){ return 29.60f-i*.058f; } // at the end the line is deleted again, so the loop closes
static G poseIde(int i,float t){ const Cell&c=ide[i%ide.size()]; int idx=c.on<0?-1:int((c.x-caretX)/CW+.5f); bool on=c.on<0||(t<10?t>=c.on:t<delT(idx)); G g; g.p=ideP(c.x,c.y,IZ,t); g.u={CW/2,0,0}; g.v={0,CW,0}; g.c=c.c; g.a=(i<(int)ide.size()&&on)?1:0; g.ch=c.ch; if(on&&c.on>0){ float p=t<10?1+.6f*std::exp(-(t-c.on)*14):1; g.u=g.u*p; g.v=g.v*p; g.c=g.c*(t<10?1+2*std::exp(-(t-c.on)*7):1); } return g; }
static void ideChrome(vector<G>&o,float t){ float a=t<10?1-ss(2.05f,2.6f,t):ss(27.4f,28.5f,t); if(a<=0) return; float back=t<10?ss(2.05f,2.9f,t)*14:(1-ss(27.4f,28.7f,t))*10;
  auto rect=[&](float x0,float x1,float y0,float y1,V c,float z,float al=1){ G g; g.p=ideP((x0+x1)/2,(y0+y1)/2,IZ+z+back,t); g.u={(x1-x0)/2,0,0}; g.v={0,(y1-y0)/2,0}; g.c=c; g.a=a*al; g.ch=SOLID; o.push_back(g); };
  rect(-9,9,-14,14,hex(0x12141C),.60f); rect(-9,9,6.95f,14,hex(0x0B0C12),.5f); rect(-5.4f,4.9f,6.95f,8.15f,hex(0x12141C),.4f); rect(-5.4f,4.9f,8.09f,8.15f,hex(0xFF8A1E),.35f); rect(-9,9,-14,-3.1f,hex(0x0B0C12),.5f); rect(-9,9,-3.13f,-3.08f,hex(0x2A2E3C),.4f);
  rect(-5.4f,9,caretY-.44f,caretY+.44f,hex(0x1C2030),.45f); rect(-9,9,-8.92f,-8.02f,hex(0xFF8A1E,.62f),.4f); int R[3]={0xFF5F57,0xFEBC2E,0x28C840}; for(int i=0;i<3;i++){ G g; g.p=ideP(-4.8f+i*.5f,8.75f,IZ+.2f+back,t); g.u={.22f,0,0}; g.v={0,.22f,0}; g.c=hex(R[i]); g.a=a*1.0f; g.ch=GLOW; o.push_back(g); o.push_back(g); o.push_back(g);} 
  { G g; g.p=ideP(4.55f,8.75f,IZ+.2f+back,t); g.u={.32f,0,0}; g.v={0,.42f,0}; g.c=hex(0x28C840,1.3f); g.a=a; g.ch='>'; o.push_back(g); }
  int n=0; if(t<10) while(n<(int)firstLine.size()&&t>=TYPE[n]) n++; else while(n<(int)firstLine.size()&&t<delT(n)) n++; float last=n?TYPE[n-1]:-1; bool blink=(t<10&&t-last<.45f&&n)||(t<10?std::fmod(t,.8f)<.5f:t>28.4f||std::fmod(t,.8f)<.5f); if(blink) rect(caretX+(n-.5f)*CW+.02f,caretX+(n-.5f)*CW+.10f,caretY-.36f,caretY+.36f,hex(0xFFB01F,2),-.05f); rect(-4.95f+3.5f*CW,-4.95f+4.4f*CW,-6.97f,-6.33f,hex(TXT,.8f),-.05f); }

// ---------- cameras ----------
static Cam camDay(float t){ Cam c; c.p={.5f*std::sin(t*.4f),3.1f-.6f*ss(6,8.5f,t)+1.0f*ss(9.2f,10.2f,t)-.6f*ss(10.8f,11.6f,t),0}; c.pitch=.085f*(1-ss(6,7.5f,t))*-1+.0f; c.pitch=-.10f+.10f*ss(5.6f,7.2f,t)-.14f*ss(9.0f,9.9f,t)+.10f*ss(10.6f,11.4f,t)-.05f*ss(11.6f,13,t); c.roll=.03f*std::sin(t*.7f)+.05f*ss(9.4f,10.3f,t)*(1-ss(10.6f,11.4f,t)); float sh=ss(10.2f,10.6f,t)*(1-ss(10.7f,11.4f,t)); c.p.x+=sh*.25f*std::sin(t*61); c.p.y+=sh*.2f*std::sin(t*53+1); return c; }
static Cam camCity(float t){ Cam c; float s=ss(14.0f,17.6f,t); c.p={.6f*std::sin(t),mix(5.5f,24,s*s),mix(-9,9,s)}; c.pitch=mix(-.02f,-1.02f,ss(14.3f,17.3f,t)); c.roll=.16f*s; return c; }
static Cam camGlobe(float t){ Cam c; c.p={0,0,mix(-2.5f,.6f,ss(16.8f,19.3f,t))-1.2f*ss(19.45f,20.5f,t)}; float k=(t>17.9f?std::exp(-(t-17.9f)*5):0)+(t>TB?1.4f*std::exp(-(t-TB)*3.5f):0); c.p.x+=.22f*k*std::sin(t*67); c.p.y+=.22f*k*std::sin(t*59+2); c.roll=.05f*std::sin(t*.8f); return c; }
static Cam camHeart(float t){ Cam c; c.p={.35f*std::sin((t-21)*.6f),0,mix(1.6f,-.2f,ss(20.8f,24.5f,t))}; c.roll=.02f*std::sin(t); return c; }

// ---------- words: typed big, deleted with backspace ----------
static void words(vector<G>&o,float t){
  for(const Word&w:WORDS){ int n=w.s.size(); float ti=w.fx==RUSH?.03f:std::min(.055f,.24f/n),td=.035f,t1=w.t1; if(t<w.t0||t>t1+n*td) continue; int left=t>t1?n-1-int((t-t1)/td):n; V o0={w.x,w.y,10}; float adv=w.adv; V ex={1,0,0},ey={0,1,0}; float k=t-w.t0; V col=hex(w.col,w.glow);
    if(w.fx==ONSUN){ V p=SUNP; float d=p.z-SUNR-1; o0=p*(d/p.z); adv=SUNR*.40f*(d/p.z); }
    if(w.fx==BOB){ o0.y+=.16f*std::sin(t*5); float a=.07f*std::sin(t*4.1f); ex=rotZ(ex,a); ey=rotZ(ey,a); }
    if(w.fx==RUSH){ o0.x=-3.2f*std::exp(-k*15)+k*.25f; ey=norm({.28f,1,0}); }
    if(w.fx==SLAM){ float z=1+2.2f*std::exp(-k*11); adv*=z*(1+.10f*ss(0,1.5f,k)); col=mix(V{3.2f,3.2f,3.2f},V{1.7f,1.55f,1.45f},ss(.1f,.7f,k)); }
    if(w.fx==ONHEART){ adv*=1+.05f*beat(t); if(t>TH) o0.y-=.0f; }
    float yaw=.10f*std::sin(t*.9f+w.y); if(w.fx!=ONSUN) ex=rotY(ex,yaw);
    if(w.fx!=ONSUN){ G s; s.p=o0+V{0,0,.6f}; s.u=ex*(adv*n*.82f); s.v=ey*(adv*1.35f); s.c={0,0,0}; s.a=.62f*ss(0,.2f,k)*(t>t1?1-(t-t1)/(n*td):1); s.ch=GLOW; o.push_back(s); }
    for(int i=0;i<std::min(n,left);i++){ float a=k-i*ti; if(a<0) break; float pop=1+.55f*std::exp(-a*16); G g; g.p=o0+ex*((i-(n-1)*.5f)*adv); g.u=ex*(adv*.5f*pop); g.v=ey*(adv*pop); g.ch=w.s[i]; g.a=sat(a*40); V cc=col*(1+1.6f*std::exp(-a*8));
      if(w.fx==SHINE) cc=cc*(1+1.6f*std::exp(-std::pow((k*1.3f-.45f-i*.09f)*6,2.f))); cc=cc*(1+.25f*env(t));
      if(w.fx!=ONSUN) for(int q=6;q>=1;q--){ G b=g; b.p=b.p+V{.010f*q*adv*1.4f,-.018f*q*adv*1.4f,.05f*q}; b.c=hex(w.col,.045f); b.a*=.95f; o.push_back(b); }
      g.c=cc; o.push_back(g); }
    // caret behind the newest letter
    int shown=std::min(std::min(n,left),int(k/ti)+1); bool act=t<w.t0+n*ti+.45f||t>t1; if(act&&shown>=0&&w.fx!=ONSUN&&w.fx!=RUSH){ G g; g.p=o0+ex*((shown-(n-1)*.5f-.42f)*adv); g.u=ex*(adv*.045f); g.v=ey*(adv*.62f); g.c=hex(0xFFB01F,2.4f); g.a=1; g.ch=SOLID; o.push_back(g); } }
  auto line=[&](const char*s,float t0,float t1,float y,float adv,int col,float k){ int n=strlen(s); if(t<t0||t>t1+.5f) return; for(int i=0;i<n;i++){ float a=t-t0-i*.035f; if(a<0) break; if(!i){ G q; q.p={0,y,10.2f}; q.u={adv*n*.85f,0,0}; q.v={0,adv*2.6f,0}; q.a=.88f*ss(0,.3f,a)*(1-ss(t1,t1+.4f,t)); q.ch=GLOW; o.push_back(q); } G g; g.p={(i-(n-1)*.5f)*adv,y,10}; g.u={adv/2,0,0}; g.v={0,adv,0}; g.c=hex(col,k*(1+1.5f*std::exp(-a*9))); g.a=1-ss(t1,t1+.4f,t); g.ch=s[i]; G b=g; b.p=b.p+V{.012f,-.02f,.05f}; b.c={0,0,0}; o.push_back(b); o.push_back(g); } };
  for(size_t i=0;i<TITLES.size();i++) line(TITLES[i].s.c_str(),11.85f+.3f*i,13.8f,TITLES[i].y,TITLES[i].adv,TITLES[i].col,1.4f);
}

// ---------- one frame ----------
static float ease(float x){ x=sat(x); return x*x*x*(x*(x*6-15)+10); }
static G blend(const G&a,const G&b,float e,int i,float amp){ if(e<=0) return a; if(e>=1) return b; G g; float s=std::sin(e*PI); g.p=mix(a.p,b.p,e)+V{(hash(i*3)-.5f)*2,(hash(i*5)-.5f)*2.4f,(hash(i*7)-.5f)*1.6f}*(s*amp); 
  float an=(hash(i*11)-.5f)*6*s; g.u=rotZ(mix(a.u,b.u,e),an); g.v=rotZ(mix(a.v,b.v,e),an); g.c=mix(a.c,b.c,e)*(1-.15f*s); g.a=mix(a.a,b.a,e); g.ch=e<.5f?(a.a>0?a.ch:b.ch):b.ch; if(b.a>0&&a.a<=0) g.ch=b.ch; return g; }
struct Cut { float t,d,amp; }; static const Cut CUTS[6]={{2.12f,1.15f,3.2f},{5.55f,1.6f,.8f},{13.6f,1.2f,2.0f},{16.75f,1.15f,3.0f},{20.35f,1.35f,3.5f},{26.55f,1.75f,2.5f}};
static void frame(Img&im,float t){
  NIGHT=ss(10.6f,11.05f,t); SUNR=mix(7.6f,6.2f,NIGHT); Cam cd=camDay(t); SUNC={0,sunY(t),44}; SUNP=view(cd,SUNC);
  V sky=t<2?V{}: hex(0x05060B,.8f); std::fill(im.d.begin(),im.d.end(),0.f); for(int i=0;i<W*H;i++){ im.d[i*3]=sky.x; im.d[i*3+1]=sky.y; im.d[i*3+2]=sky.z; }
  vector<G> o; o.reserve(N+600);
  auto glow=[&](V p,float r,V c,float a){ G g; g.p=p; g.u={r,0,0}; g.v={0,r,0}; g.c=c; g.a=a; g.ch=GLOW; o.push_back(g); };
  float day=ss(2.4f,3.3f,t)*ss(-9.f,1.f,SUNC.y)*(1-ss(13.9f,14.8f,t)); if(day>0){ V c=mix(mix(hex(0xFF7A1E,.60f),hex(0xD03A3A,.42f),ss(6,8,t)),hex(0x3A62C8,.30f),NIGHT); V p=SUNP; p.z+=25; p.x*=p.z/SUNP.z; p.y*=p.z/SUNP.z; glow(p,SUNR*(4.4f+1.2f*ss(4,4.5f,t)*(1-ss(5.3f,6.3f,t))),c,day*.9f); glow(p,SUNR*2.5f,c*1.4f,day*.6f); }
  float gl=ss(17,17.8f,t)*(1-ss(20.3f,21,t)); if(gl>0){ V p=view(camGlobe(t),{0,0,15}); float r=ss(17.85f,18.2f,t); glow(p+V{0,0,12},14,mix(hex(0x2F7BFF,.35f),hex(0xFF2A12,.40f),r),gl*.9f); float ex=t>TB?std::exp(-(t-TB)*2.2f):0; if(t>TB){ glow(p,3+9*(1-ex),V{2.3f,.85f,.2f},ex*.8f*gl); } else glow(p+V{0,0,.5f},3.1f,V{2.2f,.7f,.12f},ss(17.9f,19.4f,t)*.8f); }
  float hr=ss(21,22,t)*(1-ss(26.3f,27.2f,t)); if(hr>0) glow(view(camHeart(t),{0,2.6f,27}),13,mix(hex(0xE01840,.32f),hex(0x2A3A66,.30f),ss(TH+.4f,TH+1.8f,t)),hr*(.8f+.2f*beat(t)));
  int k=0; while(k<6&&t>=CUTS[k].t+CUTS[k].d) k++; bool mv=k<6&&t>=CUTS[k].t; Cam cc=camCity(t),cg=camGlobe(t),ch=camHeart(t);
  auto pose=[&](int s,int i)->G{ switch(s){ case 0: case 6: return poseIde(i,s?std::max(t,26.f):std::min(t,2.4f)); case 1: case 2: if(i<NS) return poseBall(cd,i,t); if(i<NS+NR) return poseRay(cd,i-NS,t); return s==1?poseGround(cd,i-NS-NR,t):poseSea(cd,i-NS-NR,t);
      case 3: if(i<NS){ G g=poseBall(cd,i,t); g.p=g.p+V{0,0,0}; g.p=view(cc,SUNC+V{0,6,30}+(ball[i].d*SUNR)); g.a*=1-ss(14.8f,15.6f,t); return g; } if(i<NS+NR){ G g=poseCity(cc,(i-NS)%(int)town.size(),t); g.a=0; return g; } return poseCity(cc,i-NS-NR,t); case 4: return poseGlobe(cg,i,t); default: return poseHeart(ch,i,t); } };
  const Cut&c=CUTS[std::min(k,5)];
  for(int i=0;i<N;i++){ G g=pose(k,i); if(mv){ float dl=hash(i*13+k)*.38f; if(k==0&&i<(int)ide.size()) dl*=.3f; float e=ease(((t-c.t)/c.d-dl)/.62f); g=blend(g,pose(k+1,i),e,i,c.amp); } if(k>0||mv) g.a*=ss(1.6f,5.5f,g.p.z); if(g.a>.004f&&g.ch!=' '&&g.p.z>.4f) o.push_back(g); }
  ideChrome(o,t); 
  std::stable_sort(o.begin(),o.end(),[](const G&a,const G&b){return a.p.z>b.p.z;}); for(auto&g:o) draw(im,g);
  o.clear(); words(o,t); for(auto&g:o) draw(im,g);
}
static void blurH(vector<float>&a,int w,int h,int r,bool vert){ int n=vert?h:w,m=vert?w:h,st=(vert?w:1)*3; vector<float> q(n); for(int j=0;j<m;j++) for(int ch=0;ch<3;ch++){ float*p=&a[(vert?j:j*w)*3+ch]; for(int it=0;it<3;it++){ for(int i=0;i<n;i++) q[i]=p[i*st]; float s=0; for(int i=-r;i<=r;i++) s+=q[std::clamp(i,0,n-1)]; for(int i=0;i<n;i++){ p[i*st]=s/(2*r+1); s+=q[std::min(i+r+1,n-1)]-q[std::max(i-r,0)]; } } } }
static void render(float t,int sub,vector<uint8_t>&out){ static thread_local Img im,ac; if(sub>1) std::fill(ac.d.begin(),ac.d.end(),0.f); for(int s=0;s<sub;s++){ frame(im,std::fmod(t+.5f*s/(sub*FPS),DUR)); if(sub>1) for(size_t i=0;i<im.d.size();i++) ac.d[i]+=im.d[i]/sub; } vector<float>&d=sub>1?ac.d:im.d;
  int w=W/4,h=H/4; vector<float> b(w*h*3); for(int y=0;y<h;y++) for(int x=0;x<w;x++) for(int c=0;c<3;c++){ float s=0; for(int j=0;j<4;j++) for(int i=0;i<4;i++) s+=std::max(0.f,std::min(d[((y*4+j)*W+x*4+i)*3+c],5.f)-.6f); b[(y*w+x)*3+c]=s/16; } vector<float> b2=b; blurH(b,w,h,2,0); blurH(b,w,h,2,1); blurH(b2,w,h,13,0); blurH(b2,w,h,13,1);
  float fl=(t>17.9f?.36f*std::exp(-(t-17.9f)*9):0)+(t>TB?.38f*std::exp(-(t-TB)*8):0); out.resize(W*H*3); uint32_t sd=t*FPS*7919;
  for(int y=0;y<H;y++) for(int x=0;x<W;x++){ float gx=std::clamp((x+.5f)/4-.5f,0.f,w-1.01f),gy=std::clamp((y+.5f)/4-.5f,0.f,h-1.01f); int i=gx,j=gy; float u=gx-i,v=gy-j; float X=2.f*x/W-1,Y=2.f*y/H-1,vg=1-.28f*(X*X*.4f+Y*Y*.6f); sd=sd*1664525u+1013904223u; float gr=((sd>>16&255)/255.f-.5f)*2.2f;
    for(int c=0;c<3;c++){ auto sm=[&](const vector<float>&q){ const float*p=&q[(j*w+i)*3+c]; return (p[0]*(1-u)+p[3]*u)*(1-v)+(p[w*3]*(1-u)+p[w*3+3]*u)*v; }; float p=(d[(y*W+x)*3+c]+.42f*sm(b)+.52f*sm(b2)+fl*(c==0?1.f:c==1?.6f:.4f))*vg; p=p*(2.51f*p+.03f)/(p*(2.43f*p+.59f)+.14f); out[(y*W+x)*3+c]=std::clamp(std::pow(sat(p),1/2.2f)*255+gr+.5f,0.f,255.f); } } }

int main(int n,char**v){ if(n<4){ fprintf(stderr,"see the top of reel.cpp\n"); return 1; } loadAssets(); loadCode(); loadWords(); ball=layoutSphere(BR); NS=ball.size(); globe=layoutSphere(GR); buildGlobe(); buildCity(N-NS-NR); buildHeart(); buildIde();
  if(!strcmp(v[1],"still")){ vector<uint8_t> o; render(atof(v[2]),n>4?atoi(v[4]):1,o); FILE*f=fopen(v[3],"wb"); fprintf(f,"P6 %d %d 255\n",W,H); fwrite(o.data(),1,o.size(),f); fclose(f); fprintf(stderr,"ball %d globe %zu heart %zu figs %zu city %zu code %zu\n",NS,globe.size(),heart.size(),figs.size(),town.size(),code.size()); return 0; }
  int a=atoi(v[2]),b=atoi(v[3]),s=n>4?atoi(v[4]):2; for(int f=a;f<b;f++){ vector<uint8_t> o; render(f/float(FPS),s,o); if(fwrite(o.data(),1,o.size(),stdout)!=o.size()) return 1; } }
