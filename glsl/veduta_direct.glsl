bool vd_n3(vec3 p,out vec3 n){
n=vec3(0.0);
if(!vd_finite3(p))return false;
float m=max(abs(p.x),max(abs(p.y),abs(p.z)));
if(!(m>0.0)||!vd_finite(m))return false;
p/=m;float len=length(p);
if(!vd_finite(len)||len<1e-6)return false;
n=p/len;return true;}
bool vd_fcomp(vec3 p,int proj,float s,out vec2 c){
c=vec2(0.0);vec3 q;
if(!vd_scale_ok(s)||!vd_n3(p,q))return false;
if(proj==0){
if(!(q.z>1e-6))return false;
c=vec2(q.x/q.z,q.y/q.z)/s;
}else if(proj==1){
float r=sqrt(q.x*q.x+q.z*q.z),den=r+q.z;
if(!vd_finite(r)||!(den>1e-6))return false;
c=vec2(2.0*q.x/den,2.0*q.y/den)/s;
}else if(proj==2){
float den=1.0+q.z;
if(!(den>1e-6))return false;
c=vec2(q.x/den,q.y/den)/s;
}else if(proj==3){
float r=sqrt(q.x*q.x+q.z*q.z);
if(!vd_finite(r)||!(r>1e-6))return false;
c=vec2(atan(q.x,q.z),asinh(q.y/r))/s;
}else if(proj==4){
float r=sqrt(q.x*q.x+q.z*q.z);
if(!vd_finite(r))return false;
r=max(r,1e-6);
float lon=(q.x==0.0&&q.z==0.0)?0.0:atan(q.x,q.z);
c=vec2(lon,atan(q.y,r))/s;
}else return false;
if(!vd_finite(c.x)||!vd_finite(c.y)){c=vec2(0.0);return false;}
return true;}
bool vd_fblend(vec3 p,vec4 scales,ivec2 proj,float blend,out vec2 c){
c=vec2(0.0);vec3 t;
if(!vd_n3(p,t))return false;
vec3 u;
if(abs(t.z)<0.9)u=normalize(cross(t,vec3(0.0,0.0,1.0)));
else u=normalize(cross(t,vec3(1.0,0.0,0.0)));
vec3 v=cross(t,u);
float sa=vd_projection_scale_for(proj.x,scales),sb=vd_projection_scale_for(proj.y,scales);
if(!vd_fcomp(t,proj.x,sa,c)){
if(!vd_fcomp(t,proj.y,sb,c))return false;}
const float eps=1e-3;
for(int i=0;i<8;i++){
vec3 f0;
if(!vd_inverse_unorm(c,scales,proj,blend,f0))return false;
float r0=dot(f0,u),r1=dot(f0,v);
if(!vd_finite(r0)||!vd_finite(r1))return false;
if(abs(r0)+abs(r1)<1e-7)break;
vec3 fx,fy;
if(!vd_inverse_unorm(c+vec2(eps,0.0),scales,proj,blend,fx))return false;
if(!vd_inverse_unorm(c+vec2(0.0,eps),scales,proj,blend,fy))return false;
float j00=(dot(fx,u)-r0)/eps,j10=(dot(fx,v)-r1)/eps;
float j01=(dot(fy,u)-r0)/eps,j11=(dot(fy,v)-r1)/eps;
float det=j00*j11-j01*j10;
if(!vd_finite(det)||abs(det)<1e-12)return false;
vec2 d=vec2(-j11*r0+j01*r1,j10*r0-j00*r1)/det;
if(!vd_finite(d.x)||!vd_finite(d.y))return false;
float step=abs(d.x)+abs(d.y);
if(!vd_finite(step))return false;
if(step>1.0)d/=step;
c+=d;
if(!vd_finite(c.x)||!vd_finite(c.y))return false;
}
vec3 chk;
if(!vd_inverse_unorm(c,scales,proj,blend,chk))return false;
float res=abs(dot(chk,u))+abs(dot(chk,v));
if(!vd_finite(res)||res>1e-3)return false;
return true;}
bool vd_fwd(vec3 p,vec4 scales,ivec2 proj,float blend,out vec2 c){
c=vec2(0.0);
if(!vd_proj_ok(proj.x)||!vd_proj_ok(proj.y)||
!vd_scale_ok(scales.x)||!vd_scale_ok(scales.y)||
!vd_scale_ok(scales.z)||!vd_scale_ok(scales.w)||
!vd_finite(blend)||blend<0.0||blend>1.0)return false;
if(blend<=0.0||proj.x==proj.y)
return vd_fcomp(p,proj.x,vd_projection_scale_for(proj.x,scales),c);
if(blend>=1.0)
return vd_fcomp(p,proj.y,vd_projection_scale_for(proj.y,scales),c);
return vd_fblend(p,scales,proj,blend,c);}
vec2 vd_forward_ndc(vec3 dir,float aspect,vec4 scales,ivec2 projections,float blend){
if(!vd_finite(aspect)||aspect<0.001||aspect>1000.0||!vd_finite3(dir))return vec2(0.0);
vec2 c;
if(!vd_fwd(vec3(dir.x,dir.y,-dir.z),scales,projections,blend,c))return vec2(0.0);
vec2 ndc=vec2(c.x,c.y*aspect);
if(!vd_finite(ndc.x)||!vd_finite(ndc.y))return vec2(0.0);
return ndc;}
vec4 vd_direct_clip(vec3 view_pos,float aspect,vec4 scales,ivec2 projections,float blend,float near_plane,float far_plane){
if(!vd_finite3(view_pos)||!vd_finite(aspect)||aspect<0.001||aspect>1000.0||
!vd_finite(near_plane)||!vd_finite(far_plane)||!(near_plane>0.0)||!(far_plane>near_plane))
return vec4(0.0);
float depth=-view_pos.z;
if(!(depth>0.0))return vec4(0.0);
vec2 c;
vec3 p=vec3(view_pos.x,view_pos.y,depth);
if(!vd_fwd(p,scales,projections,blend,c))return vec4(0.0);
float fpn=far_plane+near_plane,fmn=far_plane-near_plane;
vec4 clip=vec4(c.x*depth,c.y*aspect*depth,
depth*(fpn/fmn)-(2.0*far_plane*near_plane)/fmn,depth);
if(!vd_finite3(clip.xyz)||!vd_finite(clip.w))return vec4(0.0);
return clip;}