#version 330
in vec2 uv;
out vec4 color;
uniform sampler2D frame,previous;
uniform vec2 extent,travel,oldMargin;
uniform vec4 mask;
uniform int rotation, style, transition;
uniform bool effects;
uniform float strength, blocks;
uniform float elapsed;
uniform bool inverted, composing;
bool inside(vec2 p) { return all(greaterThanEqual(p,vec2(0))) && all(lessThanEqual(p,vec2(1))); }
vec3 sampleScreen(vec2 p) {
    if(!inside(p)) return vec3(.035,.039,.05);
    if(all(greaterThanEqual(p,mask.xy)) && all(lessThanEqual(p,mask.zw))) return vec3(.10,.09,.14);
    if ((rotation&3)==1) p=vec2(1.-p.y,p.x);
    if ((rotation&3)==3) p=vec2(p.y,1.-p.x);
    if (rotation>=4) p.x=1.-p.x;
    p=vec2(p.x,inverted?1.-p.y:p.y);
    return texture(frame,p).rgb;
}
vec4 filterFrame() {
    vec2 size=vec2(textureSize(frame,0));
    vec2 p=uv;
    float scale=min(size.x,size.y);
    if (blocks>0.) {
        float block=max(2.,round(scale*blocks*.15));
        vec2 start=floor(p*size/block)*block;
        p=(start+.5*min(vec2(block),size-start))/size;
    }
    if (strength==0.) return textureLod(frame,p,0.);
    float radius=max(1.,scale*.15*strength*strength);
    float lod=max(0.,log2(radius*.55));
    vec2 d=radius/size;
    if (style==1 || style==2) {
        vec2 axis=style==1 ? vec2(d.x,0.) : (p-.5)*strength*.35;
        vec4 sum=vec4(0.);
        for(int i=-6;i<=6;++i)
            sum+=textureLod(frame,p+axis*(float(i)/6.),max(0.,lod-2.));
        return sum/13.;
    }
    vec4 sum=vec4(0.);
    float weights=0.;
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
        vec2 offset=vec2(x,y);
        float weight=style==3 ? 1. : exp(-dot(offset,offset));
        sum+=textureLod(frame,p+offset*d*.65,lod)*weight;
        weights+=weight;
    }
    return sum/weights;
}
void main() {
    if(effects) { color=filterFrame(); return; }
    if(!composing) {
        vec2 p=(uv-.5)/extent+.5;
        color=vec4(sampleScreen(p),1.);
        return;
    }
    float a=smoothstep(0.,1.,elapsed);
    vec2 axis=abs(travel.x)>=abs(travel.y)?vec2(sign(travel.x),0.):vec2(0.,sign(travel.y));
    float pos=.5+dot(uv-.5,axis);
    if(transition==1) { color=mix(texture(previous,uv),texture(frame,uv),a); return; }
    if(transition==2) { color=pos<1.-a?texture(previous,uv):texture(frame,uv); return; }
    vec2 margin=max(vec2(0.),(1.-extent)*.5);
    float left=dot(oldMargin,abs(axis));
    float right=dot(margin,abs(axis));
    float seam=mix(1.-left,right,a);

    // Both images meet at the same moving edge. Keep linear filtering
    // inside the last complete texel of each fitted image.
    bool outgoing=pos<seam;
    vec2 size=vec2(textureSize(frame,0));
    vec2 inset=outgoing?oldMargin:margin;
    vec2 guard=(ceil(inset*size-.5)+.5)/size;
    float edge=outgoing?1.-left:right;
    vec2 p=uv+axis*(edge-seam);
    p=mix(p,clamp(p,guard,1.-guard),abs(axis));
    color=outgoing?texture(previous,p):texture(frame,p);
    // Reveal only the outer padding at the ends of the slide.
    if(outgoing && right>0.)
        color=mix(color,texture(frame,uv),smoothstep(.92,1.,a));
    if(!outgoing && left>0.)
        color=mix(texture(previous,uv),color,smoothstep(0.,.08,a));
}
