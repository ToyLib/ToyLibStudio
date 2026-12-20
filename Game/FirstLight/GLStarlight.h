#pragma once
#include "Starlight.h"
#include "glad/glad.h"
#include <stdexcept>
#include <string>

namespace firstlight {

// A private OpenGL 4.1 pass. Leave ToyLib's cached bindings intact.
class GLStarlight
{
    static constexpr int W=Starlight::W,H=Starlight::H,w=W/4,h=H/4;
    struct State
    {
        GLint program,vao,buffer,fbo,viewport[4],active,tex[2],polygon[2];
        GLint src,dst,srcAlpha,dstAlpha,eq,eqAlpha;
        static constexpr GLenum modes[]={GL_BLEND,GL_DEPTH_TEST,GL_SCISSOR_TEST,GL_CULL_FACE,
            GL_PROGRAM_POINT_SIZE,GL_DITHER,GL_STENCIL_TEST};
        GLboolean enabled[std::size(modes)],mask[4];
        State()
        {
            glGetIntegerv(GL_CURRENT_PROGRAM,&program);
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer);
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
            glGetIntegerv(GL_VIEWPORT,viewport);
            glGetIntegerv(GL_POLYGON_MODE,polygon);
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            for(int i=1;i>=0;--i)
            {
                glActiveTexture(GL_TEXTURE0+i);
                glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex[i]);
            }
            glGetIntegerv(GL_BLEND_SRC_RGB,&src);
            glGetIntegerv(GL_BLEND_DST_RGB,&dst);
            glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha);
            glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);
            glGetIntegerv(GL_BLEND_EQUATION_RGB,&eq);
            glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqAlpha);
            glGetBooleanv(GL_COLOR_WRITEMASK,mask);
            for(size_t i=0;i<std::size(modes);++i)
            {
                enabled[i]=glIsEnabled(modes[i]);
                glDisable(modes[i]);
            }
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        }
        ~State()
        {
            glUseProgram(program);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER,buffer);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
            glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
            glPolygonMode(GL_FRONT_AND_BACK,polygon[0]);
            for(int i=0;i<2;++i)
            {
                glActiveTexture(GL_TEXTURE0+i);
                glBindTexture(GL_TEXTURE_2D,tex[i]);
            }
            glActiveTexture(active);
            glBlendFuncSeparate(src,dst,srcAlpha,dstAlpha);
            glBlendEquationSeparate(eq,eqAlpha);
            glColorMask(mask[0],mask[1],mask[2],mask[3]);
            for(size_t i=0;i<std::size(modes);++i)
            {
                if(enabled[i])
                {
                    glEnable(modes[i]);
                }
                else
                {
                    glDisable(modes[i]);
                }
            }
        }
    };

    static GLuint link(const char* vertex,const char* fragment)
    {
        GLuint program=glCreateProgram();
        for(GLenum type:{GL_VERTEX_SHADER,GL_FRAGMENT_SHADER})
        {
            const char* source=type==GL_VERTEX_SHADER?vertex:fragment;
            GLuint shader=glCreateShader(type);
            glShaderSource(shader,1,&source,nullptr);
            glCompileShader(shader);
            GLint ok=0;
            glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
            if(!ok)
            {
                char log[2048]{};
                glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
                glDeleteShader(shader);
                glDeleteProgram(program);
                throw std::runtime_error(std::string("First Light GL: ")+log);
            }
            glAttachShader(program,shader);
            glDeleteShader(shader);
        }
        glLinkProgram(program);
        GLint ok=0;
        glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if(!ok)
        {
            char log[2048]{};
            glGetProgramInfoLog(program,sizeof(log),nullptr,log);
            glDeleteProgram(program);
            throw std::runtime_error(std::string("First Light GL: ")+log);
        }
        return program;
    }

    // Four one-pixel vertices per star reproduce Starlight::spot. Only the
    // brightest stars need the extra 24 pixels along the diffraction spikes.
    static constexpr auto starVertex=R"(#version 410 core
layout(location=0) in vec4 positionWeight;
layout(location=1) in vec4 colorGas;
uniform vec2 extent;
uniform int layer;
out vec3 light;
void main() {
    vec2 p=positionWeight.xy;
    float k=positionWeight.z;
    int i=gl_VertexID;
    if(layer==2)
    {
        int d=i/4+1;
        vec2 stepDir=i%2==0 ? vec2(1,0) : vec2(0,1);
        p=floor(p)+stepDir*float(i%4<2 ? d : -d);
        k*=.09/float(d*d);
    }
    else
    {
        if(layer==1)
        {
            p*=.25;
            k*=colorGas.a;
        }
        else
        {
            k*=positionWeight.w;
        }
        vec2 corner=vec2(i%2,i/2);
        vec2 b=1.0-abs(fract(p)-corner);
        k*=b.x*b.y;
        p=floor(p)+corner;
    }
    light=colorGas.rgb*k;
    gl_Position=vec4((p+.5)*2.0/extent-1.0,0,1);
    gl_PointSize=1.0;
})";
    static constexpr auto starFragment=R"(#version 410 core
in vec3 light;
out vec4 color;
void main() { color=vec4(light,0); }
)";
    static constexpr auto fullscreen=R"(#version 410 core
void main() {
    vec2 corner=vec2(gl_VertexID%2,gl_VertexID/2);
    gl_Position=vec4(corner*4.0-1.0,0,1);
})";
    static constexpr auto filterFragment=R"(#version 410 core
uniform sampler2D source;
uniform sampler2D fog;
uniform int radius;
uniform ivec2 axis;
out vec4 color;
void main() {
    ivec2 p=ivec2(gl_FragCoord.xy);
    if(radius>0)
    {
        ivec2 size=textureSize(source,0);
        ivec2 edge=min(p,size-1-p);
        if(any(lessThan(edge,axis*radius)))
        {
            discard;
        }
        vec3 sum=vec3(0);
        for(int i=-radius;i<=radius;++i)
        {
            sum+=texelFetch(source,p+axis*i,0).rgb;
        }
        color=vec4(sum/float(2*radius+1),1);
        return;
    }
    ivec2 q=min(p/4,textureSize(fog,0)-2);
    vec2 a=vec2(p%4)*.25;
    vec3 gas=mix(mix(texelFetch(fog,q,0),texelFetch(fog,q+ivec2(1,0),0),a.x),
                 mix(texelFetch(fog,q+ivec2(0,1),0),texelFetch(fog,q+1,0),a.x),a.y).rgb;
    vec3 light=texelFetch(source,p,0).rgb+gas+vec3(.019,.028,.061);
    vec3 v=min(floor(light*96.0),vec3(8191));
    color=vec4(floor(255.0*v/(v+96.0))/255.0,1);
})";

    struct Sample { float x,y,k,weight,r,g,b,gas; };
    std::vector<Sample> samples,bright,sky;
    GLuint vao{},buffer{},fbo{},planes[3]{},stars{},filter{};

    void target(GLuint texture,int width,int height,bool clear)
    {
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        {
            throw std::runtime_error("First Light GL: incomplete framebuffer");
        }
        glViewport(0,0,width,height);
        constexpr float zero[4]{};
        if(clear)
        {
            glClearBufferfv(GL_COLOR,0,zero);
        }
    }

    void init()
    {
        stars=link(starVertex,starFragment);
        filter=link(fullscreen,filterFragment);
        glGenFramebuffers(1,&fbo);
        glGenVertexArrays(1,&vao);
        glBindVertexArray(vao);
        glGenBuffers(1,&buffer);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        for(unsigned i=0;i<2;++i)
        {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(Sample),
                                   reinterpret_cast<void*>(i*4*sizeof(float)));
            glVertexAttribDivisor(i,1);
        }
        glGenTextures(3,planes);
        for(int i=0;i<3;++i)
        {
            glBindTexture(GL_TEXTURE_2D,planes[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F,i?w:W,i?h:H,0,GL_RGBA,GL_FLOAT,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        }
        glBindTexture(GL_TEXTURE_2D,0);
        for(auto s:Starlight::background())
        {
            sky.push_back({float(s.x),float(s.y),s.light*1.42f,1,.68f,.83f,1,0});
        }
    }
public:
    GLStarlight()=default;
    GLStarlight(const GLStarlight&)=delete;
    GLStarlight& operator=(const GLStarlight&)=delete;
    ~GLStarlight()
    {
        glDeleteTextures(3,planes);
        glDeleteBuffers(1,&buffer);
        glDeleteVertexArrays(1,&vao);
        glDeleteFramebuffers(1,&fbo);
        glDeleteProgram(stars);
        glDeleteProgram(filter);
    }

    unsigned render(const Cosmos& cosmos,float yaw,float pitch,float zoom,bool arms,GLuint output)
    {
        State restore;
        if(!vao)
        {
            init();
        }
        samples.clear();
        bright.clear();
        Starlight::project(cosmos,yaw,pitch,zoom,arms,[&](float x,float y,auto c,float k,float heat,bool spike){
            Sample s{x,y,k,2.05f,c.red,c.green,c.blue,.57f-.19f*heat};
            samples.push_back(s);
            if(spike)
            {
                bright.push_back(s);
            }
        });
        const auto visible=static_cast<GLsizei>(samples.size());
        samples.insert(samples.end(),sky.begin(),sky.end());

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,samples.size()*sizeof(Sample),samples.data(),GL_STREAM_DRAW);
        glEnable(GL_PROGRAM_POINT_SIZE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE,GL_ONE);
        glUseProgram(stars);
        const GLint layer=glGetUniformLocation(stars,"layer"),extent=glGetUniformLocation(stars,"extent");
        target(planes[1],w,h,true);
        glUniform2f(extent,w,h);
        glUniform1i(layer,1);
        glDrawArraysInstanced(GL_POINTS,0,4,visible);
        target(planes[0],W,H,true);
        glUniform2f(extent,W,H);
        glUniform1i(layer,0);
        glDrawArraysInstanced(GL_POINTS,0,4,static_cast<GLsizei>(samples.size()));
        if(!bright.empty())
        {
            glBufferData(GL_ARRAY_BUFFER,bright.size()*sizeof(Sample),bright.data(),GL_STREAM_DRAW);
            glUniform1i(layer,2);
            glDrawArraysInstanced(GL_POINTS,0,24,static_cast<GLsizei>(bright.size()));
        }

        glDisable(GL_BLEND);
        glUseProgram(filter);
        glUniform1i(glGetUniformLocation(filter,"source"),0);
        const GLint fog=glGetUniformLocation(filter,"fog");
        glUniform1i(fog,0); // Both samplers must be complete even on blur-only passes.
        const GLint radius=glGetUniformLocation(filter,"radius"),axis=glGetUniformLocation(filter,"axis");
        for(int r:{2,3})
        {
            glUniform1i(radius,r);
            for(int i:{0,1})
            {
                glBindTexture(GL_TEXTURE_2D,planes[1+i]);
                target(planes[2-i],w,h,r==2 && i==0);
                glUniform2i(axis,1-i,i);
                glDrawArrays(GL_TRIANGLES,0,3);
            }
        }
        glBindTexture(GL_TEXTURE_2D,planes[0]);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,planes[1]);
        target(output,W,H,false);
        glUniform1i(fog,1);
        glUniform1i(radius,0);
        glDrawArrays(GL_TRIANGLES,0,3);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
        return visible;
    }
};
} // namespace firstlight
