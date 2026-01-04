#include <stdbool.h>
#include <config.h>
#include "../intro_framework/src/audio.h"
#include "../intro_framework/src/utilities.h"

#define SUPPLEXHEIGHT 0.448
#define SCEPTICHEIGHT 0.1

#define OFFSCREEN_WIDTH 320
#define OFFSCREEN_HEIGHT 300

extern void (*intro_mouse_moved)(ivec2);
extern void (*intro_mouse_clicked)(bool);

void setup_audio_system(void);
bool initIntro(void);
void renderIntro(void);

void setup_logos(void);
void setup_font(void);
void setup_background_fbo(void);
void setup_page(char **lines, struct FBOELEM *fbo, bool highlight);
void setup_page_flip(void);
void setup_amiga_fx(void);
void setup_drops(void);

void draw_text(void);
void draw_background_lines(void);
void draw_buffer_line(ivec2 from, ivec2 to, uint32_t col);
void draw_amiga_fx(void);
void draw_drops(void);

void mouse_moved(ivec2 rel_pos);
void mouse_clicked(bool wasleft);

char *vs_default = "#version 330 core\x0a layout(location = 0) in vec3 vertexPosition;" \
"layout(location = 1) in vec2 vertexUV; out vec2 UV;" \
"void main() { UV = vec2(vertexUV.x, 1. - vertexUV.y); gl_Position = vec4(vertexPosition, 1.); }\0";

char *fs_default = "#version 330 core\x0a in vec2 UV; out vec4 color; uniform sampler2D spritemap;" \
"void main() { vec3 chkCol = texture2D(spritemap, UV).rgb; float a = ceil((chkCol.r+chkCol.g+chkCol.b) / 3.);" \
"color = vec4(chkCol, a); }\0";

char *vs_font = "#version 330 core\x0a layout(location = 0) in vec3 vertexPosition;" \
"layout(location = 1) in vec2 vertexUV; uniform vec2 shadowShift; out vec2 UV;" \
"void main() { UV = vec2(vertexUV.x, 1. - vertexUV.y); vec3 shiftPos = vec3(vertexPosition.x + shadowShift.x, vertexPosition.y + shadowShift.y, vertexPosition.z); " \
"gl_Position = vec4(shiftPos, 1.); }\0";

char *fs_font = "#version 330 core\x0a in vec2 UV; out vec4 color; uniform sampler2D spritemap;" \
"uniform vec3 fontColor;" \
"void main() { vec3 chkCol = texture2D(spritemap, UV).rgb; float a = ceil((chkCol.r+chkCol.g+chkCol.b) / 3.);" \
"color = vec4(fontColor * a, a); }\0";

char *vs_pageswitch = "#version 330 core\x0a layout(location = 0) in vec3 vertexPosition;" \
"layout(location = 1) in vec2 vertexUV; out vec2 UV;" \
"void main() { UV = vertexUV; gl_Position = vec4(vertexPosition, 1.); }\0";

char *fs_pageswitch = "#version 330 core\x0a uniform vec2 resolution; uniform sampler2D texture0; uniform sampler2D texture1;" \
"uniform float slider; uniform float side; in vec2 UV; out vec4 fragColor; " \
"void main(void) { vec2 npc = gl_FragCoord.xy / resolution.xy; " \
"vec4 texela = texture2D(texture0, UV); vec4 texelb = texture2D(texture1, UV); " \
"float am, bm; npc.x -= ((npc.y / 4.) * side); am = ceil(clamp(npc.x - slider, 0., 1.)); " \
"bm = abs(floor(clamp(npc.x - slider, -1., 0.))); vec4 col = (texela * am) + (texelb * bm); " \
"fragColor = col; }";

char *fs_amiga_decrunch = "#version 330 core\x0a uniform float time; uniform vec2 resolution;" \
"out vec4 color; uniform sampler2D texture0; in vec2 UV; float rand(float n) { return fract(sin(n) * 43758.5453); } " \
"void main(void) { float curY = floor(gl_FragCoord.y/max(abs(rand(time)*50.), 10.)); vec3 texel = texture2D(texture0, UV).rgb;" \
"float s = ceil(clamp(texel.r+texel.g+texel.b, 0., 1.)); vec3 rast; rast.x = rand(curY+time); rast.y = rand(curY+time*.6); "
"rast.z = rand(curY+time*0.7); vec3 cOut = (texel * s) + rast; color=vec4(cOut, 1.); }\0";

char *fs_color_only = "#version 330 core\x0a out vec4 color; uniform vec3 colour; " \
"void main() { color = vec4(colour, 1.); }\0";

char *vs_drops = "#version 330 core\x0a layout(location = 0) in vec3 vertexPosition; uniform vec2 dropcenter;" \
"layout(location = 1) in vec2 vertexUV; out vec2 UV; uniform float dropscale; " \
"void main() { UV = vec2(vertexUV.x, 1. - vertexUV.y); vec2 xPos = vec2(vertexPosition.x * dropscale, vertexPosition.y * dropscale);" \
"gl_Position = vec4(vec2(dropcenter.x + xPos.x, dropcenter.y + xPos.y), 0., 1.); }\0";

char *fs_drops = "#version 330 core\x0a in vec2 UV; out vec4 color; uniform sampler2D texture0; " \
"uniform vec2 resolution; const float dropPixels = 0.18f;" \
"void main() { vec2 npc = gl_FragCoord.xy/resolution.xy; " \
"vec4 texel = texture2D(texture0, UV); float a = ceil(clamp((texel.r + texel.g + texel.b)/3., 0., 1.)); " \
"texel *= a * ceil(clamp(npc.y - dropPixels, 0., 1.)); color = texel; }";

struct renderObject *logo_supplex_ro, *logo_sceptic_ro, *drop_ro, *text_ro, *fbo_lines_ro, *page_flip_ro;
struct renderObject *amiga_decrunch_ro, *amiga_boot_ro, *amiga_dos_ro;
struct bmpFont *font_main;
struct FBOELEM pages_fbo[5];

GLint font_color_location, font_shadowShift_location;
GLint flip_slider_location, flip_side_location, color_only_location;
GLint decrunch_time_location, drop_center_location, drop_scale_location;
GLuint font_texture, lines_texture, amigados_texture;

const ivec2 linescreen_fbo_resolution = { .width = OFFSCREEN_WIDTH, .height = OFFSCREEN_HEIGHT };
uint32_t texture_buffer[OFFSCREEN_WIDTH * OFFSCREEN_HEIGHT];
unsigned int current_page = 0;

vec2 font_size_ndc = { .x = 2./90., .y = 2./36. };
ivec2 rel_mouse_pos = { .x = 0, .y = 0 };
float text_y_start = .42;
bool redraw_page = false, is_amiga_pre = true;

float flip_page_start = 0., flip_page_end = 0.;

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// topleft => right (slider start = -(1./6.), end = 1., side = 1. )
char *page_one[] = { 
    "Proudly Present:", 
    " ",
    "B.C. KID +4",
    "Capitaltrainer #96 by Logo 7!",
    "Cracked by Dual Crew!",
    "------------------------------------",
    " ",
    " ", // 7
    "UNLIMITED LIVES                      OFF", // 37
    "UNLIMITED ENERGY                     OFF",
    "INVULNERABILITY                      OFF",
    "IN GAME-KEYS                         OFF",
    "START GAME", // 12
    " ",
    "Game-keys are 1-5 for different shields",
    "(1=normal and invulnerable if selected)",
    "HELP for higher jump/green shield on/off!!",
    " ",
    " ",
    "-See Next Page-",
    "\0" 
};

// bottomleft => right (top) (slider start = 0., end = 1.+(1./6.), side = -1)
char *page_two[] = {
    "Call Our Boards",
    "For The Latest In Warez!",
    " ",
    "THE DEVIL'S DEN (WHq.):  +1-714-273-0630",
    "WORLD VIOLATION (EHq.):  +49-40-524-4517",
    "THE DARK TOWER  (USHq):  +1-801-476-9068",
    "CRAZY WORLD     (SHq.):  +46-8-605-4434",
    "METAL DECADE    (GHq.):  +49-711-7775990",
    "HIDDEN POWER    (SiTE):  +39-(0)40350660",
    "THE TERRORDOME  (SiTE):  +49-ELITE ONLY!",
    " ",
    "ONLY For Demos and Technomusic Write:",
    " ",
    "Frap/SUPPLEX",
    "37 Stetchworth Drive,",
    "Boothstown, Worsley, Manchester, M28 4FU",
    "England",
    " ",
    " ",
    "-See Next Page-",
    "\0"
};

// bottomright => topleft (slider start = 1., end = -(1./6.), slide = 1)
char *page_three[] = {
    " ",
    " ",
    " ",
    "* Menu-Credits *",
    " ",
    "Coding by ........ Wigwam/Sceptic",
    "Graphics by ....... Flite/Sceptic",
    "Music by ............ WOTW/Gothic",
    " ",
    "Capitaltrainer by ........ Logo 7",
    "Moral Support by ........... Mark",
    " ",
    "AND DON'T FORGET!!!",
    " ",
    "THE COUNTDOWN HAS BEGUN!",
    "ONLY *4* CAPTRAS LEFT TO 100!",
    " ",
    " ",
    " ",
    "-See Next Page-",
    "\0"
};

// topright => bottomleft (slider start = 1.+(1/6), end = 0, side = -1)
char *page_four[] = {
    " ",
    "Some Shout-Outs To",
    " ",
    "*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*",
    " ",
    "Alpha Flight, Anthrox, Crystal",
    " ",
    "D-Tect, Dual Crew, Fairlight",
    " ",
    "Kefrens, Legend, Rebels, Skid Row",
    " ",
    "Spreadpoint, The Silents, T.K.K.",
    " ",
    "Tristar & Red Sector Inc.",
    " ",
    "*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*",
    " ",
    " ",
    " ",
    "START GAME",
    "\0"
};

// .x = start, .y = end, .z = side :P
vec3 page_slider[] = {
    { .x = -(1./4.), .y = 1., .z = 1. },
    { .x = 0., .y = 1.+(1./4.), .z = -1. },
    { .x = 1., .y = -(1./4.), .z = 1.},
    { .x = 1+(1./4.), .y = 0., .z = -1.}
};

char text_false[] = "OFF"; // 36
char text_true[] = " ON";
char **pages_start[] = {
    NULL, page_one, page_two, page_three, page_four
};

bool text_status[4] = { false };

#define MAX_DROPS 11

unsigned int drop_start_positions_len = MAX_DROPS;
float drop_cury_positions[MAX_DROPS];
float drop_scale[MAX_DROPS];
float drop_downspeed[MAX_DROPS];

vec2 dropSize;

vec3 drop_start_positions[] = {
    { .x = -0.3000, .y = 0.8770, .z = 0. },
    { .x = -0.3281, .y = 0.7070, .z = 0. },
    { .x = -0.2250, .y = 0.7266, .z = 0. },
    { .x = -0.1250, .y = 0.6113, .z = 0. },
    { .x = -0.0281, .y = 0.6035, .z = 0. },
    { .x = 0.0234, .y = 0.7012, .z = 0. },
    { .x = 0.0672, .y = 0.7793, .z = 0. },
    { .x = 0.1125, .y = 0.6504, .z = 0. },
    { .x = 0.2188, .y = 0.7266, .z = 0. },
    { .x = 0.2094, .y = 0.6094, .z = 0. },
    { .x = 0.2906, .y = 0.7051, .z = 0. }
};

vec3 amiga_boot_colours[] = {
    { .r = 0.2627, .g = 0.2667, .b = 0.2627 },
    { .r = 0.5333, .g = 0.5333, .b = 0.5333 },
    { .r = 1., .g = 1., .b = 1. }
};

vec3 amiga_bg_colour = { .r = 0.0000, .g = 0.3333, .b = 0.6667 };

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

/*  "drop" absolut positions:
    448,53
    430,151
    496,138
    560,204
    622,208
    655,150
    683,106
    712,181
    780,137
    774,203
    826,150
*/



#ifdef AS_USE_FTPLAY
extern SDL_Thread* audio_pt_handle;
int ftplay_run_pt(void *data);

int ftplay_run_pt(void *data) {
    audio_play();
    return 0;
}
#endif

void setup_audio_system(void) {
    extern unsigned char music[];
    extern unsigned int music_len;
#ifdef AS_USE_CFLOD
    audio_initialize(music, music_len);
    audio_play();
#endif
#ifdef AS_USE_FTPLAY
    audio_initialize((uint8_t*)music, music_len, false, true);    
#endif
}

void setup_font(void) {
    extern char font[];
    extern unsigned int font_len;

    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = NULL, .type = GL_STATIC_DRAW, .buffSize = 500 * 6 * sizeof(vec3), .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = NULL, .type = GL_STATIC_DRAW, .buffSize = 500 * 6 * sizeof(vec2), .vecLen = 2 };
    text_ro = ro_new();
    text_ro->shaderPrg = loadShaders(vs_font, fs_font);
    font_texture = createTexturefromPNG(font, font_len, GL_NEAREST, NULL);
    ro_appendTexture(text_ro, font_texture, "spritemap");
    font_color_location = ro_appendShaderLocation(text_ro, "fontColor", GL3FV);
    font_shadowShift_location = ro_appendShaderLocation(text_ro, "shadowShift", GL2FV);
    ro_setRenderBuffers(text_ro, &bd_p, &bd_u, NULL);
    text_ro->bufferSize = 0;
    generateFontMap(' ', 'z'+1, 25, 4, &font_main, 0);
}

void setup_logos(void) {
    extern char supplex[];
    extern char sceptic[];

    extern unsigned int supplex_len;
    extern unsigned int sceptic_len;

    vec3 supplexPos[6] = {
    { .x = -.35,.y = .95f - SUPPLEXHEIGHT,.z = 0. }, // tl
    { .x = .35,.y = .95f - SUPPLEXHEIGHT,.z = 0. },  // tr 
    { .x = -.35,.y = .95f,.z = 0. },  // bl
    { .x = -.35,.y = .95f,.z = 0. },  // bl    
    { .x = .35,.y = .95f - SUPPLEXHEIGHT,.z = 0. },  // tr 
    { .x = .35,.y = .95f,.z = 0. }   // br 
    };

    vec3 scepticPos[6] = {
    { .x = .65,.y = -.65f - SCEPTICHEIGHT,.z = 0. }, // tl
    { .x = .80,.y = -.65f - SCEPTICHEIGHT,.z = 0. },  // tr 
    { .x = .65,.y = -.65f,.z = 0. },  // bl
    { .x = .65,.y = -.65f,.z = 0. },  // bl    
    { .x = .80,.y = -.65f - SCEPTICHEIGHT,.z = 0. },  // tr 
    { .x = .80,.y = -.65f,.z = 0. }   // br 
    };

    vec2 logoUV[6] = {
    { .x = 0.f, .y = 0.f },
    { .x = 1.f, .y = 0.f },
    { .x = 0.f, .y = 1.f },
    { .x = 0.f, .y = 1.f },
    { .x = 1.f, .y = 0.f },
    { .x = 1.f, .y = 1.f }
    };

    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = &supplexPos[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec3) * 6, .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = &logoUV[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec2) * 6, .vecLen = 2 };
        
    logo_sceptic_ro = ro_new();
    logo_supplex_ro = ro_new();

    logo_supplex_ro->shaderPrg = loadShaders(vs_default, fs_default);
    ro_appendTexture(logo_supplex_ro, createTexturefromPNG(supplex, supplex_len, GL_NEAREST, NULL), "spritemap");
    ro_setRenderBuffers(logo_supplex_ro, &bd_p, &bd_u, NULL);
    logo_supplex_ro->bufferSize = 6;

    struct bufferDesc bd_s = { .dataType = GL_FLOAT, .optData = &scepticPos[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec3) * 6, .vecLen = 3 };
    logo_sceptic_ro->shaderPrg = loadShaders(vs_default, fs_default);
    ro_appendTexture(logo_sceptic_ro, createTexturefromPNG(sceptic, sceptic_len, GL_NEAREST, NULL), "spritemap");
    ro_setRenderBuffers(logo_sceptic_ro, &bd_s, &bd_u, NULL);
    logo_sceptic_ro->bufferSize = 6;
}

void setup_background_fbo(void) {
    vec3 backgroundPos[6] = {
    { .x = -1.,.y = -.65f,.z = 0. }, // tl
    { .x = 1.,.y = -.65f,.z = 0. },  // tr 
    { .x = -1.,.y = .51f,.z = 0. },  // bl
    { .x = -1.,.y = .51f,.z = 0. },  // bl    
    { .x = 1.,.y = -.65f,.z = 0. },  // tr 
    { .x = 1.,.y = .51f,.z = 0. }   // br 
    };

    vec2 backgroundUV[6] = {
    { .x = 0.f, .y = 0.15f },
    { .x = 1.f, .y = 0.15f }, 
    { .x = 0.f, .y = .85f },
    { .x = 0.f, .y = .85f },
    { .x = 1.f, .y = 0.15f },
    { .x = 1.f, .y = .85f }
    };

	GLenum status;

   	glGenTextures(1, &lines_texture);
	glBindTexture(GL_TEXTURE_2D, lines_texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, linescreen_fbo_resolution.width, linescreen_fbo_resolution.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

    fbo_lines_ro = ro_new();
    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = &backgroundPos[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec3) * 6, .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = &backgroundUV[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec2) * 6, .vecLen = 2 };
    fbo_lines_ro->shaderPrg = loadShaders(vs_default, fs_default);
    ro_appendTexture(fbo_lines_ro, lines_texture, "spritemap");
    ro_setRenderBuffers(fbo_lines_ro, &bd_p, &bd_u, NULL);
    fbo_lines_ro->bufferSize = 6;    
    ro_syncBuffers(fbo_lines_ro);
}

void setup_page(char **lines, struct FBOELEM *fbo, bool highlight) {
    vec3 font_color = { .r = 0.4000, .g = 0.8000, .b = 1.0000 };
    vec3 font_shadow = { .r = 0., .g = 0., .b = 0.1333 };
    vec3 font_highlight = { .r = 1., .g = 1., .b = 1. };
    vec2 shadowShift = { .x = (8./1280.), .y = -(8./1024.) };
    vec2 shadowNrm = { .x = 0., .y = 0. };
    vec2 startPos = { .y = text_y_start };
    vec2 npc_mouse = { -1. + 2. * ((float)rel_mouse_pos.x /(float)intro_resolution.x), -1. + 2. * (1.f - ((float)rel_mouse_pos.y /(float)intro_resolution.y)) };
    int highlightLine = -1;
    char tmpcurLine[64] = { 0 };

    activateFBO(fbo);
    glClearColor(0., 0., 0., 0.);
    glClear(GL_COLOR_BUFFER_BIT);

    if (text_ro->buffers[0]) {
        free (text_ro->buffers[0]);
        free (text_ro->buffers[1]);
        text_ro->buffers[0] = text_ro->buffers[1] = NULL;
        text_ro->bufferSize = 0;
    }

    for (unsigned int line = 0; line < 20; line++) {
        char *curLine = lines[line];
        float lineWidth = (float)strlen(curLine)*font_size_ndc.width;
        startPos.x = -lineWidth/2.;

        if (highlight && ((npc_mouse.y > startPos.y) && (npc_mouse.y < startPos.y + font_size_ndc.height))) {
            highlightLine = line;
            startPos.y -= font_size_ndc.y;
            continue;
        }

        if (current_page == 1) {
            if ((line > 7) && (line < 12)) {
                char *newText = text_status[line-8] ? text_true : text_false;
                memcpy(&tmpcurLine[0], curLine, 37);
                tmpcurLine[37] = newText[0];
                tmpcurLine[38] = newText[1];
                tmpcurLine[39] = newText[2];       
                tmpcurLine[40] = 0;
                curLine = tmpcurLine;
            }
        }

        ro_appendText(text_ro, startPos, font_main, font_size_ndc, 0, 1, curLine, 65535);
        startPos.y -= font_size_ndc.y;
    }

    ro_syncBuffers(text_ro);

    // draw shadow first!
    ro_setShaderUniformValue(text_ro, font_color_location, &font_shadow);
    ro_setShaderUniformValue(text_ro, font_shadowShift_location, &shadowShift);
    ro_draw(text_ro, false);

    // overwr. w. colored text  
    ro_setShaderUniformValue(text_ro, font_color_location, &font_color);
    ro_setShaderUniformValue(text_ro, font_shadowShift_location, &shadowNrm);
    ro_draw(text_ro, false);

    if (highlightLine != -1) {
        free (text_ro->buffers[0]);
        free (text_ro->buffers[1]);
        text_ro->buffers[0] = text_ro->buffers[1] = NULL;
        text_ro->bufferSize = 0;

        startPos.y = text_y_start - (font_size_ndc.height*(float)highlightLine);
        startPos.x = -((float)strlen(lines[highlightLine])*font_size_ndc.width)/2.f;

        if (((highlightLine > 7) && (highlightLine < 12)) && current_page == 1) {
            char *newText = text_status[highlightLine-8] ? text_true : text_false;
            memcpy(&tmpcurLine[0], lines[highlightLine], 37);
            tmpcurLine[37] = newText[0];
            tmpcurLine[38] = newText[1];
            tmpcurLine[39] = newText[2];       
            tmpcurLine[40] = 0;
            ro_appendText(text_ro, startPos, font_main, font_size_ndc, 0, 1, tmpcurLine, 65535);
        } else
            ro_appendText(text_ro, startPos, font_main, font_size_ndc, 0, 1, lines[highlightLine], 65535);

        ro_syncBuffers(text_ro);

        // draw shadow first!
        ro_setShaderUniformValue(text_ro, font_color_location, &font_shadow);
        ro_setShaderUniformValue(text_ro, font_shadowShift_location, &shadowShift);
        ro_draw(text_ro, false);

        // overwr. w. highlighted text  
        ro_setShaderUniformValue(text_ro, font_color_location, &font_highlight);
        ro_setShaderUniformValue(text_ro, font_shadowShift_location, &shadowNrm);
        ro_draw(text_ro, false);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void setup_page_flip(void) {
    vec2 resolution = { .x = intro_resolution.x, .y = intro_resolution.y };
    extern vec3 fullscreen_quad[6];
    vec2 flipUV[6] = {
    { .x = 0.f, .y = 0.f },
    { .x = 1.f, .y = 0.f },
    { .x = 0.f, .y = 1.f },
    { .x = 0.f, .y = 1.f },
    { .x = 1.f, .y = 0.f },
    { .x = 1.f, .y = 1.f }
    };

    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = &fullscreen_quad[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec3) * 6, .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = &flipUV[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec2) * 6, .vecLen = 2 };

    page_flip_ro = ro_new();
    page_flip_ro->shaderPrg = loadShaders(vs_pageswitch, fs_pageswitch);
    ro_setRenderBuffers(page_flip_ro, &bd_p, &bd_u, NULL);
    ro_appendTexture(page_flip_ro, 1, "texture0");
    ro_appendTexture(page_flip_ro, 1, "texture1");
    flip_side_location = ro_appendShaderLocation(page_flip_ro, "side", GL1FV);
    flip_slider_location = ro_appendShaderLocation(page_flip_ro, "slider", GL1FV);
    ro_setShaderUniformValue(page_flip_ro, ro_appendShaderLocation(page_flip_ro, "resolution", GL2FV), &resolution);
    page_flip_ro->bufferSize = 6;
    ro_syncBuffers(page_flip_ro);
}

void setup_amiga_fx(void) {
    extern vec3 fullscreen_quad[6];
    extern unsigned char amigados[];
    extern unsigned int amigados_len;

    amigados_texture = createTexturefromPNG(amigados, amigados_len, GL_NEAREST, NULL);
    vec2 res = { .x = intro_resolution.x, .y = intro_resolution.y };

    vec2 amigaUV[6] = {
    { .x = 0.f, .y = 0.f },
    { .x = 1.f, .y = 0.f },
    { .x = 0.f, .y = 1.f },
    { .x = 0.f, .y = 1.f },
    { .x = 1.f, .y = 0.f },
    { .x = 1.f, .y = 1.f }
    };

    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = &fullscreen_quad[0], .type = GL_STATIC_DRAW, .buffSize = 6 * sizeof(vec3), .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = &amigaUV[0], .type = GL_STATIC_DRAW, .buffSize = 6 * sizeof(vec2), .vecLen = 2 };

    amiga_decrunch_ro = ro_new();
    amiga_boot_ro = ro_new();
    amiga_dos_ro = ro_new();
    amiga_decrunch_ro->shaderPrg = loadShaders(vs_default, fs_amiga_decrunch);
    amiga_boot_ro->shaderPrg = loadShaders(vs_default, fs_color_only);
    amiga_dos_ro->shaderPrg = loadShaders(vs_default, fs_default);

    ro_setRenderBuffers(amiga_boot_ro, &bd_p, &bd_u, NULL);
    ro_setRenderBuffers(amiga_decrunch_ro, &bd_p, &bd_u, NULL);
    ro_setRenderBuffers(amiga_dos_ro, &bd_p, &bd_u, NULL);

    ro_appendTexture(amiga_decrunch_ro, amigados_texture, "texture0");
    ro_appendTexture(amiga_dos_ro, amigados_texture, "spritemap");

    color_only_location = ro_appendShaderLocation(amiga_boot_ro, "colour", GL3FV);
    decrunch_time_location = ro_appendShaderLocation(amiga_decrunch_ro, "time", GL1FV);

    ro_setShaderUniformValue(amiga_decrunch_ro, ro_appendShaderLocation(amiga_decrunch_ro, "resolution", GL2FV), &res);

    amiga_decrunch_ro->bufferSize = 6;
    amiga_boot_ro->bufferSize = 6;
    amiga_dos_ro->bufferSize = 6;
}

void setup_drops(void) {
    extern unsigned char drop[];
    extern unsigned int drop_len;
    extern ivec2 intro_resolution;

    vec2 resolution = { .x = (float)intro_resolution.x, .y = (float)intro_resolution.y };
    GLuint drop_texture;

    vec3 dropQuad[6] = {
    { .x = -dropSize.width / 2.,.y = -dropSize.height / 2., .z = 0. }, // tl
    { .x = dropSize.width / 2.,.y = -dropSize.height / 2.,. z = 0. },  // tr 
    { .x = -dropSize.width / 2.,.y = dropSize.height / 2., .z = 0. },  // bl
    { .x = -dropSize.width / 2.,.y = dropSize.height / 2., .z = 0. },  // bl    
    { .x = dropSize.width / 2.,.y = -dropSize.height / 2., .z = 0. },  // tr 
    { .x = dropSize.width / 2.,.y = dropSize.height / 2., .z = 0. }   // br 
    };

    vec2 dropUV[6] = {
    { .x = 0.f, .y = 0.f },
    { .x = 1.f, .y = 0.f },
    { .x = 0.f, .y = 1.f },
    { .x = 0.f, .y = 1.f },
    { .x = 1.f, .y = 0.f },
    { .x = 1.f, .y = 1.f }
    };

    struct bufferDesc bd_p = { .dataType = GL_FLOAT, .optData = &dropQuad[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec3) * 6, .vecLen = 3 };
    struct bufferDesc bd_u = { .dataType = GL_FLOAT, .optData = &dropUV[0], .type = GL_STATIC_DRAW, .buffSize = sizeof(vec2) * 6, .vecLen = 2 };

    for (unsigned int c = 0; c < drop_start_positions_len; c++) {
        drop_scale[c] = 1.f;
        drop_cury_positions[c] = -2.2 + ((rand() % 350) / 500.f);
        drop_downspeed[c] = 0.015;
    }

    drop_ro = ro_new();
    drop_texture = createTexturefromPNG(drop, drop_len, GL_NEAREST, NULL);
    drop_ro->shaderPrg = loadShaders(vs_drops, fs_drops);
    ro_appendTexture(drop_ro, drop_texture, "texture0");
    drop_center_location = ro_appendShaderLocation(drop_ro, "dropcenter", GL2FV);
    drop_scale_location = ro_appendShaderLocation(drop_ro, "dropscale", GL1FV);
    ro_setShaderUniformValue(drop_ro, ro_appendShaderLocation(drop_ro, "resolution", GL2FV), &resolution);
    ro_setRenderBuffers(drop_ro, &bd_p, &bd_u, NULL);
    drop_ro->bufferSize = 6;
    ro_syncBuffers(drop_ro);
}

bool initIntro(void) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);

    intro_mouse_moved = mouse_moved;
    intro_mouse_clicked = mouse_clicked;

    setup_audio_system();
    setup_logos();
    setup_font();
    setup_background_fbo();

    for (unsigned int c = 0; c < 5; c++)
        createFBO(&pages_fbo[c]);
    glBindFramebuffer(GL_FRAMEBUFFER, pages_fbo[0].fbo);
    glClearColor(0., 0., 0., 0.);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    setup_page(page_one, &pages_fbo[1], false);
    setup_page(page_two, &pages_fbo[2], false);
    setup_page(page_three, &pages_fbo[3], false);
    setup_page(page_four, &pages_fbo[4], false);
    setup_page_flip();

    setup_amiga_fx();

    dropSize = (vec2){ .width = (1.f/(float)intro_resolution.width) * 48.f, .height = (1.f/(float)intro_resolution.height) * 64.f };

    setup_drops();

    flip_page_start = 0.;
    flip_page_end = 0.;

    return true;
}

void renderIntro(void) {
    glClearColor(0.06640625, 0.19921875, 0.33203125, 1.);
    glClear(GL_COLOR_BUFFER_BIT);

    if (is_amiga_pre) {
        draw_amiga_fx();
        return;
    }

    ro_draw(logo_sceptic_ro, false);

    draw_background_lines();    
    draw_text();        

    ro_draw(logo_supplex_ro, false);    

    draw_drops();
}

void draw_text(void) {
    static bool isDone = false;
    if ((flip_page_end >= intro_seconds) && (flip_page_start <= intro_seconds)) {
        // "in motion"        
        float ip = (1./(flip_page_end-flip_page_start)) * (flip_page_end-intro_seconds);
        float dt = (page_slider[current_page].x * ip) + ((1.-ip) * page_slider[current_page].y);

        page_flip_ro->textures[0] = pages_fbo[current_page + (current_page > 1 ? 1 : 0)].texture;
        page_flip_ro->textures[1] = pages_fbo[current_page + (current_page < 2 ? 1 : 0)].texture;
        ro_setShaderUniformValue(page_flip_ro, flip_side_location, &page_slider[current_page].z);
        ro_setShaderUniformValue(page_flip_ro, flip_slider_location, &dt);
        ro_draw(page_flip_ro, false);
        isDone = true;
    } else {
        if (isDone) {
            current_page++;
            isDone = false;
            flip_page_end = 0.;
            flip_page_start = 0.;
        }
        fullscreenBlit(pages_fbo[current_page].texture);
    }
}

void draw_buffer_line(ivec2 from, ivec2 to, uint32_t col) {
    int x0 = from.x;
    int y0 = from.y;
    int x1 = to.x;
    int y1 = to.y;

    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    if (from.y < 0 || to.y < 0)
        return;

    while (1) {
        if (x0 >= 0 && x0 < linescreen_fbo_resolution.width && y0 >= 0 && y0 < linescreen_fbo_resolution.height) {
            texture_buffer[y0 * linescreen_fbo_resolution.width + x0] = col;
        }

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;
        if (e2 >= dy) { 
            err += dy; 
            x0 += sx; 
        }
        if (e2 <= dx) { 
            err += dx; 
            y0 += sy; 
        }
    }
}

void draw_background_lines(void) {
    union colour {
        uint32_t col32;
        uint8_t col8[4];
    };
    union colour bg_colour = { .col8[0] = 0, .col8[1] = 34, .col8[2] = 68, .col8[3] = 255 };
    union colour line_bright = { .col8[0] = 34, .col8[1] = 68, .col8[2] = 119, .col8[3] = 255 };
    union colour line_dark = { .col8[0] = 0, .col8[1] = 0, .col8[2] = 34, .col8[3] = 255 };

    float zfactor = 1.5f;   // the "depth"
    unsigned int yStep = linescreen_fbo_resolution.height / 3;
    static int yMove = OFFSCREEN_HEIGHT / 3;

    for (unsigned int idx = 0; idx < linescreen_fbo_resolution.width * linescreen_fbo_resolution.height; idx++)
        texture_buffer[idx] = bg_colour.col32;

    // the vert. lines:
    draw_buffer_line((ivec2){ .x = 15, .y = 0}, (ivec2){ .x = 15, .y = linescreen_fbo_resolution.height} , line_bright.col32);
    draw_buffer_line((ivec2){ .x = 305, .y = 0}, (ivec2){ .x = 305, .y = linescreen_fbo_resolution.height} , line_bright.col32);

    draw_buffer_line((ivec2){ .x = 140, .y = 0}, (ivec2){ .x = 140, .y = linescreen_fbo_resolution.height} , line_bright.col32);
    draw_buffer_line((ivec2){ .x = 180, .y = 0}, (ivec2){ .x = 180, .y = linescreen_fbo_resolution.height} , line_bright.col32);

    draw_buffer_line((ivec2){ .x = 70, .y = 0}, (ivec2){ .x = 70, .y = linescreen_fbo_resolution.height} , line_bright.col32);
    draw_buffer_line((ivec2){ .x = 250, .y = 0}, (ivec2){ .x = 250, .y = linescreen_fbo_resolution.height} , line_bright.col32);

    draw_buffer_line((ivec2){ .x = 115, .y = 0}, (ivec2){ .x = 115, .y = linescreen_fbo_resolution.height} , line_bright.col32);
    draw_buffer_line((ivec2){ .x = 205, .y = 0}, (ivec2){ .x = 205, .y = linescreen_fbo_resolution.height} , line_bright.col32);

    draw_buffer_line((ivec2){ .x = 160, .y = 0}, (ivec2){ .x = 160, .y = linescreen_fbo_resolution.height} , line_bright.col32);

    // drawing like it's 1989!
    for (unsigned int c = 0; c < 6; c++) {
        int rly = (c * yStep)+yMove;
        int fky_a = ((float)(((c*yStep)+yMove) - (linescreen_fbo_resolution.height / 2.)) / zfactor) + (linescreen_fbo_resolution.height / 2.);

        draw_buffer_line((ivec2){.x = 15, .y = rly }, (ivec2){ .x = 160, .y = fky_a }, line_bright.col32 );
        draw_buffer_line((ivec2){.x = 160, .y = fky_a }, (ivec2){ .x = 305, .y = rly }, line_bright.col32);
    }

    // finishing top & bottom:
    draw_buffer_line((ivec2){ .x = 0, .y = 45 }, (ivec2){ .x = linescreen_fbo_resolution.width, .y = 45 }, line_dark.col32);
    draw_buffer_line((ivec2){ .x = 0, .y = 46 }, (ivec2){ .x = linescreen_fbo_resolution.width, .y = 46 }, line_bright.col32);

    draw_buffer_line((ivec2){ .x = 0, .y = linescreen_fbo_resolution.height - 47 }, (ivec2){ .x = linescreen_fbo_resolution.width, .y = linescreen_fbo_resolution.height - 47 }, line_dark.col32);
    draw_buffer_line((ivec2){ .x = 0, .y = linescreen_fbo_resolution.height - 46 }, (ivec2){ .x = linescreen_fbo_resolution.width, .y = linescreen_fbo_resolution.height - 46 }, line_bright.col32);

    glBindTexture(GL_TEXTURE_2D, lines_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, linescreen_fbo_resolution.width, linescreen_fbo_resolution.height, GL_RGBA,  GL_UNSIGNED_BYTE, &texture_buffer[0]);
    glBindTexture(GL_TEXTURE_2D, 0);

    fbo_lines_ro->textures[0] = lines_texture;
    ro_draw(fbo_lines_ro, false);

    if (yMove > 3)
        yMove = yMove - 3;
    else 
        yMove = OFFSCREEN_HEIGHT / 3;
}

void draw_amiga_fx(void) {
    static int stg = 0;
    static float stgNextTime = 1.5f;

    if (stg == 5)
        return;
    
    if (stg < 3) {
        if (intro_seconds >= stgNextTime) {
            stg++;
            if (stg == 3)
                stgNextTime = intro_seconds + 2.5f;
            else
                stgNextTime = intro_seconds + 1.5f;
        }
        ro_setShaderUniformValue(amiga_boot_ro, color_only_location, &amiga_boot_colours[stg]);
        ro_draw(amiga_boot_ro, false);
    } else if (stg == 3) {
        glClearColor(amiga_bg_colour.r, amiga_bg_colour.g, amiga_bg_colour.b, 1.);
        glClear(GL_COLOR_BUFFER_BIT);
        ro_draw(amiga_dos_ro, false);
        if (intro_seconds >= stgNextTime) {
            stg++;
            stgNextTime = intro_seconds + 2.f;
        }
    } else if (stg == 4) {
        ro_setShaderUniformValue(amiga_decrunch_ro, decrunch_time_location, &intro_seconds);
        ro_draw(amiga_decrunch_ro, false);
        if (intro_seconds >= stgNextTime) {
            stg++;
            is_amiga_pre = false;
            audio_play();
            flip_page_start = intro_seconds;
            flip_page_end = intro_seconds + 1.5f;
        }
    }
}

void draw_drops(void) {
    float drop_scale_increase = 0.05;
    float drop_position_decrease = 0.015;

    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    for (unsigned int c = 0; c < drop_start_positions_len; c++) {
        vec3 curP = (vec3){ .x = drop_start_positions[c].x, .y = drop_start_positions[c].y + drop_cury_positions[c], 0.};
        ro_setShaderUniformValue(drop_ro, drop_scale_location, &drop_scale[c]);
        ro_setShaderUniformValue(drop_ro, drop_center_location, &curP);
        ro_draw(drop_ro, false);

        if (drop_scale[c] < 1.f) {
            if (drop_scale[c] >= 1.)
                drop_scale[c] = 1.f;
            else
                drop_scale[c] += drop_scale_increase;
        } else {
            if (drop_cury_positions[c] < -2.5) {
                drop_scale[c] = 0.f;
                drop_cury_positions[c] = 0.f;
                drop_downspeed[c] = 0.012 + (float)((rand() % 25) / 1000.f);
            } else {
                drop_cury_positions[c] -= drop_downspeed[c];
            }
        }
    }
}

void mouse_moved(ivec2 rel_pos) {
    rel_mouse_pos = rel_pos;
    if (current_page == 0)
        return;

    setup_page(pages_start[current_page], &pages_fbo[current_page], true);
}

void mouse_clicked(bool wasleft) {
    vec2 npc_mouse = { -1. + 2. * ((float)rel_mouse_pos.x /(float)intro_resolution.x), -1. + 2. * (1.f - ((float)rel_mouse_pos.y /(float)intro_resolution.y)) };
    float inLines = text_y_start - (20.f * font_size_ndc.y);
    int curClickLine = 21;

    if (flip_page_start != 0.)
        return;

    if ((npc_mouse.y < text_y_start + font_size_ndc.height) && (npc_mouse.y > inLines)) {
        curClickLine = abs((int)((npc_mouse.y - text_y_start) / font_size_ndc.height))+1;
    }

    if (curClickLine > 19)
        return;

    if (current_page == 1 && ((curClickLine > 7) && (curClickLine < 12))) {
        text_status[curClickLine-8] = !text_status[curClickLine-8];
        setup_page(pages_start[1], &pages_fbo[1], true);
        return;
    }

    if (curClickLine == 19) {
        if (current_page < 4) {
            flip_page_start = intro_seconds;
            flip_page_end = flip_page_start + 1.5f;
        }
    }   
}