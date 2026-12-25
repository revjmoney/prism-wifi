// Prism WiFi: a Wi-Fi scanner in plain C and OpenGL ES 2.
// Copyright (c) 2026 Rev. J. Money, https://jmscnc.com. MIT License, credits in CREDITS.md.
// Tap = orbit / spectrum. Drag = turn. Hold = demo mode with made-up networks.
#include <android/native_activity.h>
#include <android/bitmap.h>
#include <android/configuration.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <jni.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "Prism", __VA_ARGS__)
#define MAXN 96
#define SEG 32
typedef struct { int id, freq, center, width, conn; float rssi; double seen; char mac[20], name[100]; } In;          // written by the scan thread
typedef struct { int id, tex, rank, txt; float rssi, al, ang, lab, x, y, z, s, w, sx, sy, sr, flash, k[3]; } Orb;    // owned by the render thread

static ANativeActivity *act; static JavaVM *vm; static jobject wifi;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER, qmu = PTHREAD_MUTEX_INITIALIZER;
static In nets[MAXN]; static int nextId = 1; static volatile int pulseReq, run, awake; static pthread_t rt; static ANativeWindow *win; static AInputQueue *queue;
static In in[MAXN]; static Orb o[MAXN]; static int spectrum, demo, LW = 256, LH = 56; static float uyaw, upitch, U = 1, six;   // U: interface scale, six: 1 while 6 GHz networks are in view

static double now(void) { struct timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float mixf(float a, float b, float k) { return a + (b - a) * k; }
static float strength(float r) { return clampf((r + 95) / 60, 0, 1); }
static int band(int f) { return f < 3000 ? 0 : f < 5925 ? 1 : 2; }
static float perMhz(int b) { return b == 0 ? 4.4f / 80 : b == 1 ? mixf(5.4f, 2.6f, six) / 665 : 2.6f / 1200; }       // 5 GHz makes room when 6 GHz shows up
static float chanX(const In *n) { int b = band(n->freq); return b == 0 ? -5.2f + (n->center - 2402) * perMhz(0) : b == 1 ? -.2f + (n->center - 5170) * perMhz(1) : 2.7f + (n->center - 5925) * perMhz(2); }
static int chan(int f) { return f == 2484 ? 14 : f < 3000 ? (f - 2407) / 5 : f < 5925 ? (f - 5000) / 5 : f == 5935 ? 2 : (f - 5950) / 5; }

// ---------- demo mode: invented networks, safe for screenshots ----------
static In fake[MAXN];
static void demoNets(double t) {
    static const struct { const char *n; short f, w, r; } D[] = {{"Chrome Comet", 5785, 80, -46}, {"Chrome Comet", 2437, 20, -41}, {"Moon Base Alpha", 2412, 20, -52}, {"Disco Toaster", 5220, 80, -55}, {"Neon Otter", 2462, 20, -57}, {"The LAN Before Time", 5500, 80, -60},
        {"Laser Llama", 2437, 20, -62}, {"Velvet Volcano", 5745, 40, -65}, {"Quantum Waffle", 2412, 20, -67}, {"Bigfoot Basecamp", 5260, 40, -69}, {"Cosmic Burrito", 2462, 20, -71}, {"Martian Embassy", 5580, 80, -73}, {"Nacho WiFi", 2452, 20, -75}, {"Haunted Router", 2427, 20, -78},
        {"Glitter Goblin", 5180, 80, -80}, {"Robot Picnic", 2412, 20, -82}, {"Turbo Snail", 5660, 80, -84}, {"Pixel Pirates", 2462, 20, -86}, {"Sneaky Cactus", 2437, 20, -88}, {"Banana Satellite", 5825, 20, -90}, {"", 2412, 20, -74}, {"", 5785, 80, -77}, {"", 2437, 20, -83}, {"", 5320, 20, -87}, {"Hologram Hotel", 6115, 160, -58}, {"Zero Gravity Cafe", 6435, 80, -70}, {"Electric Yeti", 6755, 160, -79}};
    for (int i = 0; i < (int)(sizeof D / sizeof *D); i++) { In *q = &fake[i]; strlcpy(q->name, D[i].n, 100); q->id = 100000 + i; q->freq = D[i].f; q->width = D[i].w; q->center = D[i].f + (D[i].w - 20) / 2; q->conn = !i; q->rssi = D[i].r + 2.5f * sinf((float)floor(t / 2) * .9f + i * 1.7f); }
    static double last; if (t - last > 9) { last = t; pulseReq = 1; }
}

// ---------- Wi-Fi: Android only offers scans through its Java API, so call it over JNI ----------
static void *scanner(void *u) {
    JNIEnv *e; (*vm)->AttachCurrentThread(vm, &e, 0);
    jclass W = (*e)->GetObjectClass(e, wifi), L = (*e)->FindClass(e, "java/util/List"), R = (*e)->FindClass(e, "android/net/wifi/ScanResult"), I = (*e)->FindClass(e, "android/net/wifi/WifiInfo");
    jmethodID start = (*e)->GetMethodID(e, W, "startScan", "()Z"), get = (*e)->GetMethodID(e, W, "getScanResults", "()Ljava/util/List;"), info = (*e)->GetMethodID(e, W, "getConnectionInfo", "()Landroid/net/wifi/WifiInfo;");
    jmethodID size = (*e)->GetMethodID(e, L, "size", "()I"), at = (*e)->GetMethodID(e, L, "get", "(I)Ljava/lang/Object;"), bss = (*e)->GetMethodID(e, I, "getBSSID", "()Ljava/lang/String;"), rs = (*e)->GetMethodID(e, I, "getRssi", "()I");
    jfieldID fS = (*e)->GetFieldID(e, R, "SSID", "Ljava/lang/String;"), fB = (*e)->GetFieldID(e, R, "BSSID", "Ljava/lang/String;"), fL = (*e)->GetFieldID(e, R, "level", "I"), fF = (*e)->GetFieldID(e, R, "frequency", "I"),
             fW = (*e)->GetFieldID(e, R, "channelWidth", "I"), fC = (*e)->GetFieldID(e, R, "centerFreq0", "I"), fT = (*e)->GetFieldID(e, R, "timestamp", "J");
    double lastScan = -99; jlong newest = 0;
    for (;; sleep(1)) {
        if (!awake) continue;
        double t = now(); (*e)->PushLocalFrame(e, 400);
        if (t - lastScan > 31) { (*e)->CallBooleanMethod(e, wifi, start); lastScan = t; }        // Android's limit is 4 scans per 2 minutes
        if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
        jobject wi = (*e)->CallObjectMethod(e, wifi, info); char mine[20] = ""; int mr = -127;
        if (wi) { jstring b = (*e)->CallObjectMethod(e, wi, bss); mr = (*e)->CallIntMethod(e, wi, rs); if (b) { const char *c = (*e)->GetStringUTFChars(e, b, 0); strlcpy(mine, c, 20); (*e)->ReleaseStringUTFChars(e, b, c); } }
        jobject list = (*e)->CallObjectMethod(e, wifi, get); if ((*e)->ExceptionCheck(e)) { (*e)->ExceptionClear(e); list = 0; }
        int n = list ? (*e)->CallIntMethod(e, list, size) : 0; jlong top = newest;
        for (int i = 0; i < n; i++) {
            jobject r = (*e)->CallObjectMethod(e, list, at, i); jstring s = (*e)->GetObjectField(e, r, fS), b = (*e)->GetObjectField(e, r, fB);
            const char *cs = s ? (*e)->GetStringUTFChars(e, s, 0) : 0, *cb = (*e)->GetStringUTFChars(e, b, 0); jlong ts = (*e)->GetLongField(e, r, fT); if (ts > top) top = ts;
            int w = (*e)->GetIntField(e, r, fW), c0 = (*e)->GetIntField(e, r, fC), fr = (*e)->GetIntField(e, r, fF), lv = (*e)->GetIntField(e, r, fL);
            pthread_mutex_lock(&mu); int k = -1, fre = -1;
            for (int j = 0; j < MAXN; j++) { if (nets[j].id && !strcmp(nets[j].mac, cb)) { k = j; break; } if (!nets[j].id && fre < 0) fre = j; }
            if (k < 0 && fre >= 0) { k = fre; memset(&nets[k], 0, sizeof(In)); strlcpy(nets[k].mac, cb, 20); nets[k].id = nextId++; }
            if (k >= 0) { In *q = &nets[k]; strlcpy(q->name, cs ? cs : "", 100); q->freq = fr; q->width = w == 1 ? 40 : w == 2 ? 80 : w == 5 ? 320 : w > 2 ? 160 : 20; q->center = w && c0 ? c0 : fr; q->seen = t; q->conn = !strcmp(cb, mine); q->rssi = q->conn && mr > -127 ? mr : lv; }
            pthread_mutex_unlock(&mu);
            if (cs) (*e)->ReleaseStringUTFChars(e, s, cs); (*e)->ReleaseStringUTFChars(e, b, cb); (*e)->DeleteLocalRef(e, r); if (s) (*e)->DeleteLocalRef(e, s); (*e)->DeleteLocalRef(e, b);
        }
        if (n) { pthread_mutex_lock(&mu); for (int j = 0; j < MAXN; j++) if (nets[j].id && t - nets[j].seen > 65) nets[j].id = 0; pthread_mutex_unlock(&mu); }
        if (top > newest) { newest = top; if (!demo) pulseReq = 1; LOG("scan: %d access points", n); }
        (*e)->PopLocalFrame(e, 0);
    }
    return 0;
}

// ---------- shaders ----------
#define HP "precision highp float;\n"
static const char *BGV = "attribute vec2 p; varying vec2 u; void main(){u=p; gl_Position=vec4(p,0.,1.);}";
static const char *BGF = HP "varying vec2 u; uniform vec4 g; void main(){ float t=g.x,x=u.x*g.z+g.y; vec3 c=mix(vec3(.030,.022,.075),vec3(.006,.007,.022),u.y*.5+.5);"
    "float w=sin(x*1.3+t*.09+sin(x*2.1-t*.06)*.8)*.10,w2=sin(x*.9-t*.07+2.+sin(x*1.7+t*.05)*.9)*.13;"
    "c+=vec3(.05,.42,.46)*exp(-abs(u.y-.46-w)*4.5)*(.55+.45*sin(x*5.+t*.25+sin(x*2.3-t*.1)*2.2))*.38;"
    "c+=vec3(.46,.12,.52)*exp(-abs(u.y-.18-w2)*3.4)*(.55+.45*sin(x*3.4-t*.2+sin(x*3.1+t*.13)*2.))*.30;"
    "gl_FragColor=vec4(c+(fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5)/200.,1.);}";
static const char *FLV = "attribute vec2 p; uniform mat4 vp; varying vec2 w; void main(){w=p*13.; gl_Position=vp*vec4(w.x,0.,w.y,1.);}";
static const char *FLF = HP "varying vec2 w; uniform vec4 g; uniform vec3 eye; void main(){ float t=g.x,m=g.y,pu=g.z,r=length(w),lw=.010+.0022*length(vec3(w.x,0.,w.y)-eye);"
    "float q=smoothstep(lw,0.,abs(r-2.5))+smoothstep(lw,0.,abs(r-3.5))+smoothstep(lw,0.,abs(r-4.5))+smoothstep(lw,0.,abs(r-5.5));"
    "float b=pow(fract((atan(w.y,w.x)+t*.55)/6.28318),9.)*smoothstep(5.7,5.2,r)*smoothstep(.5,1.6,r);"
    "vec3 c=(vec3(.36,.56,1.)*q*(.26+.9*b)+vec3(.16,.42,.95)*b*.30+vec3(.42,.60,1.)*exp(-r*1.15)*.55)*(1.-m);"
    "vec2 a=abs(fract(w-.5)-.5); c+=vec3(.30,.45,.95)*smoothstep(lw,0.,min(a.x,a.y))*.20*m*smoothstep(7.,2.,r);"
    "c+=mix(vec3(.30,.95,1.),vec3(.95,.45,1.),pu)*exp(-abs(r-pu*9.)*4.5)*.75*(1.-pu)*step(0.,pu); gl_FragColor=vec4(c*smoothstep(12.,3.,r),0.);}";
static const char *ORV = "attribute vec2 p; uniform mat4 v,pr; uniform vec4 c; uniform float flip; varying vec2 u; void main(){u=vec2(p.x,p.y*flip)*2.5; vec4 q=v*vec4(c.xyz,1.); q.xy+=p*2.5*c.w; gl_Position=pr*q;}";
static const char *ORF = HP "varying vec2 u; uniform vec4 k,g; uniform mat3 iv; void main(){ float r=length(u); if(r>2.5) discard; vec3 K=k.rgb,col=vec3(0.); float cov=smoothstep(1.,.955,r);"
    "float hal=exp(-max(r-.92,0.)*3.1)*smoothstep(2.5,1.15,r)*g.z; vec3 oc=K*hal*.62+hal*hal*.05+mix(K,vec3(1.),.6)*smoothstep(.055,0.,abs(r-1.42))*g.y;"
    "if(r<1.){ vec3 n=vec3(u,sqrt(1.-r*r)),rf=iv*vec3(2.*n.z*n.xy,2.*n.z*n.z-1.),nw=iv*n; float f=1.-n.z,fr=.06+.94*f*f*f,az=atan(rf.x,rf.z);"
    " vec3 env=mix(vec3(.035,.03,.10),vec3(.05,.09,.20),smoothstep(-.2,.9,rf.y))+vec3(.55,.70,1.)*exp(-abs(rf.y-.02)*9.)*.55;"
    " env+=vec3(1.,.97,.93)*smoothstep(.20,.12,abs(rf.y-.62))*smoothstep(-.15,.25,sin(az*2.+.6))*1.5;"
    " env+=vec3(.45,.95,1.)*smoothstep(.07,.03,abs(rf.y-.27))*smoothstep(.2,.5,sin(az*3.-1.))*.8+K*exp(-abs(rf.y+.45)*4.)*.35;"
    " vec3 ir=.5+.5*cos(6.28318*(f*1.25+g.x+n.y*.18+vec3(0.,.33,.67)));"
    " col=K*(.10+.34*smoothstep(-.7,1.,nw.y)+pow(n.z,2.5)*.22)+env*mix(K*.75+.25,vec3(1.),fr)*(.45+.9*fr)+ir*f*f*.75;"
    " col+=(K+.25)*pow(max(dot(n,vec3(.372,-.766,.479)),0.),5.)*.75+pow(max(dot(n,vec3(-.421,.621,.661)),0.),130.)*1.5+pow(max(dot(n,vec3(.503,.423,.754)),0.),320.)*.8;"
    " col/=1.+col*.22; }"
    "float mi=step(.0001,g.w); gl_FragColor=vec4(mix(oc,col,cov)*k.a*mix(1.,g.w,mi),cov*k.a*mix(1.,.55,mi));}";
static const char *RBV = "attribute vec2 p; uniform mat4 vp; uniform vec4 b; varying vec2 u; varying float h; void main(){u=p; float s=1.-p.x*p.x; h=s*abs(b.z); gl_Position=vp*vec4(b.x+p.x*b.y,s*p.y*b.z,b.w,1.);}";
static const char *RBF = HP "varying vec2 u; varying float h; uniform vec4 k,g; void main(){ float e=(1.-u.y)*h; vec3 c=k.rgb*((.05+.20*u.y*u.y)*(.6+.4*sin(u.x*7.+g.y*9.-g.x*.8+sin(u.x*3.+g.x*.5)*1.6))+exp(-e*5.)*.34)+mix(k.rgb,vec3(1.),.65)*exp(-e*30.)*.85;"
    "gl_FragColor=vec4(c*k.a*smoothstep(0.,.25,h),0.);}";
static const char *BMV = "attribute vec2 p; uniform mat4 vp; uniform vec4 b,c; varying vec2 u; void main(){u=vec2(p.x*.5+.5,p.y); gl_Position=vp*vec4(mix(vec3(0.,1.05,0.),b.xyz,u.x)+c.xyz*p.y,1.);}";
static const char *BMF = HP "varying vec2 u; uniform vec4 k,g; void main(){ float c=exp(-u.y*u.y*22.),h=exp(-u.y*u.y*4.)*.22*(1.-u.y*u.y),d=pow(.5+.5*sin(u.x*24.-g.x*5.),8.); gl_FragColor=vec4((k.rgb*(c*.45+h)+c*d*.9)*smoothstep(0.,.12,u.x)*smoothstep(1.,.9,u.x)*k.a,0.);}";
static const char *LBV = "attribute vec2 p; uniform vec4 b; varying vec2 u; void main(){u=vec2(p.x*.5+.5,.5-p.y*.5); gl_Position=vec4(b.xy+p*b.zw,0.,1.);}";
static const char *LBF = "precision mediump float; varying vec2 u; uniform sampler2D s; uniform vec4 k; void main(){gl_FragColor=texture2D(s,u)*k.a;}";
typedef struct { GLuint p; GLint vp, v, pr, iv, g, k, b, c, eye, flip; } Prog;
static GLuint shader(GLenum t, const char *s) {
    GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, 0); glCompileShader(h); GLint ok; glGetShaderiv(h, GL_COMPILE_STATUS, &ok);
    if (!ok) { char l[900]; glGetShaderInfoLog(h, 900, 0, l); LOG("SHADER ERROR %s\n%s", l, s); } return h;
}
static Prog prog(const char *v, const char *f) {
    Prog q; GLuint p = q.p = glCreateProgram(); glAttachShader(p, shader(GL_VERTEX_SHADER, v)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, f)); glBindAttribLocation(p, 0, "p"); glLinkProgram(p);
#define U(n) q.n = glGetUniformLocation(p, #n)
    U(vp); U(v); U(pr); U(iv); U(g); U(k); U(b); U(c); U(eye); U(flip); return q;
}

// ---------- labels: Android draws the text once per change, the GPU does the rest ----------
static void text(JNIEnv *e, int *tex, const char *top, const char *sub) {
    (*e)->PushLocalFrame(e, 40);
    jclass B = (*e)->FindClass(e, "android/graphics/Bitmap"), Cf = (*e)->FindClass(e, "android/graphics/Bitmap$Config"), C = (*e)->FindClass(e, "android/graphics/Canvas"), P = (*e)->FindClass(e, "android/graphics/Paint"), T = (*e)->FindClass(e, "android/graphics/Typeface"), A = (*e)->FindClass(e, "android/graphics/Paint$Align");
    jobject cfg = (*e)->GetStaticObjectField(e, Cf, (*e)->GetStaticFieldID(e, Cf, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
    jobject b = (*e)->CallStaticObjectMethod(e, B, (*e)->GetStaticMethodID(e, B, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;"), LW, LH, cfg);
    jobject c = (*e)->NewObject(e, C, (*e)->GetMethodID(e, C, "<init>", "(Landroid/graphics/Bitmap;)V"), b), p = (*e)->NewObject(e, P, (*e)->GetMethodID(e, P, "<init>", "(I)V"), 1);
    jmethodID ts = (*e)->GetMethodID(e, P, "setTextSize", "(F)V"), col = (*e)->GetMethodID(e, P, "setColor", "(I)V"), dr = (*e)->GetMethodID(e, C, "drawText", "(Ljava/lang/String;FFLandroid/graphics/Paint;)V"), tf = (*e)->GetMethodID(e, P, "setTypeface", "(Landroid/graphics/Typeface;)Landroid/graphics/Typeface;"), mk = (*e)->GetStaticMethodID(e, T, "create", "(Ljava/lang/String;I)Landroid/graphics/Typeface;");
    (*e)->CallVoidMethod(e, p, (*e)->GetMethodID(e, P, "setTextAlign", "(Landroid/graphics/Paint$Align;)V"), (*e)->GetStaticObjectField(e, A, (*e)->GetStaticFieldID(e, A, "CENTER", "Landroid/graphics/Paint$Align;")));
    (*e)->CallVoidMethod(e, p, (*e)->GetMethodID(e, P, "setShadowLayer", "(FFFI)V"), 5.0 * U, 0.0, 1.0 * U, (jint)0xE6000010);
    jstring s = (*e)->NewStringUTF(e, top); (*e)->CallObjectMethod(e, p, tf, (*e)->CallStaticObjectMethod(e, T, mk, (*e)->NewStringUTF(e, "sans-serif-medium"), 0));
    (*e)->CallVoidMethod(e, p, ts, 21.0 * U); (*e)->CallVoidMethod(e, p, col, -1); float w = (*e)->CallFloatMethod(e, p, (*e)->GetMethodID(e, P, "measureText", "(Ljava/lang/String;)F"), s);
    if (w > LW - 12) (*e)->CallVoidMethod(e, p, ts, 21.0 * U * (LW - 12) / w); (*e)->CallVoidMethod(e, c, dr, s, LW / 2.0, 23.0 * U, p);
    (*e)->CallObjectMethod(e, p, tf, (*e)->CallStaticObjectMethod(e, T, mk, (*e)->NewStringUTF(e, "sans-serif-light"), 0));
    (*e)->CallVoidMethod(e, p, ts, 18.0 * U); (*e)->CallVoidMethod(e, p, col, (jint)0xFFCBD8FF); (*e)->CallVoidMethod(e, c, dr, (*e)->NewStringUTF(e, sub), LW / 2.0, 46.0 * U, p);
    if (!*tex) { GLuint x; glGenTextures(1, &x); *tex = x; } glBindTexture(GL_TEXTURE_2D, *tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    void *px; if (!AndroidBitmap_lockPixels(e, b, &px)) { glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, LW, LH, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); AndroidBitmap_unlockPixels(e, b); }
    (*e)->CallVoidMethod(e, b, (*e)->GetMethodID(e, B, "recycle", "()V")); if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e); (*e)->PopLocalFrame(e, 0);
}

static void label(JNIEnv *e, In *n, Orb *q) {
    int r = (int)lroundf(n->rssi), key = r * 1000 - chan(n->freq); if (q->tex && q->txt == key) return; q->txt = key;
    char t[48]; snprintf(t, 48, "%d dBm   ch %d", r, chan(n->freq)); text(e, &q->tex, n->name[0] ? n->name : "Hidden network", t);
}

static void input(void) {
    static float lx, ly, mv; pthread_mutex_lock(&qmu); AInputEvent *ev;
    while (queue && AInputQueue_getEvent(queue, &ev) >= 0) {
        if (AInputQueue_preDispatchEvent(queue, ev)) continue; int done = 0;
        if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_MOTION) {
            float x = AMotionEvent_getX(ev, 0), y = AMotionEvent_getY(ev, 0); int a = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK; done = 1;
            if (a == AMOTION_EVENT_ACTION_DOWN) mv = 0;
            else if (a == AMOTION_EVENT_ACTION_MOVE) { mv += fabsf(x - lx) + fabsf(y - ly); if (mv > 15 * U) { uyaw -= (x - lx) * .006f / U; upitch = clampf(upitch + (y - ly) * .004f / U, -.35f, .8f); } }
            else if (a == AMOTION_EVENT_ACTION_UP && mv <= 15 * U) { if (AMotionEvent_getEventTime(ev) - AMotionEvent_getDownTime(ev) < 600000000LL) spectrum = !spectrum; else { demo = !demo; for (int i = 0; i < MAXN; i++) o[i].id = in[i].id = 0; } }
            lx = x; ly = y;
        }
        AInputQueue_finishEvent(queue, ev, done);
    }
    pthread_mutex_unlock(&qmu);
}
static int byRssi(const void *a, const void *b) { float x = o[*(int *)a].rssi, y = o[*(int *)b].rssi; return (x < y) - (x > y); }
static int byDepth(const void *a, const void *b) { float x = o[*(int *)a].w, y = o[*(int *)b].w; return (x < y) - (x > y); }

static Prog P[6]; enum { BG, FL, OR, RB, BM, LB };
static void orb(float x, float y, float z, float s, const float *k, float al, float ph, float sel, float glow, int mir) {
    if (s < .004f) return; Prog *q = &P[OR]; glUniform4f(q->c, x, mir ? -y : y, z, s); glUniform4f(q->k, k[0], k[1], k[2], al);
    glUniform4f(q->g, ph, sel, glow, mir ? fmaxf(.02f, .34f * expf(-(y - s) * .55f)) : 0); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void *render(void *u) {
    JNIEnv *e; (*vm)->AttachCurrentThread(vm, &e, 0);
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d, 0, 0); EGLConfig cf; EGLint nc, ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    eglChooseConfig(d, ca, &cf, 1, &nc); EGLSurface sf = eglCreateWindowSurface(d, cf, win, 0); EGLContext cx = eglCreateContext(d, cf, 0, xa); eglMakeCurrent(d, sf, sf, cx);
    P[BG] = prog(BGV, BGF); P[FL] = prog(FLV, FLF); P[OR] = prog(ORV, ORF); P[RB] = prog(RBV, RBF); P[BM] = prog(BMV, BMF); P[LB] = prog(LBV, LBF);
    float mesh[8 + (SEG + 1) * 4] = {-1, -1, 1, -1, -1, 1, 1, 1}; for (int i = 0; i <= SEG; i++) { float *m = mesh + 8 + i * 4; m[0] = m[2] = -1 + 2.f * i / SEG; m[1] = 0; m[3] = 1; }
    GLuint vb; glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, sizeof mesh, mesh, GL_STATIC_DRAW); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, 0); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (int i = 0; i < MAXN; i++) o[i].tex = 0;
    AConfiguration *ac = AConfiguration_new(); AConfiguration_fromAssetManager(ac, act->assetManager); int dpi = AConfiguration_getDensity(ac); AConfiguration_delete(ac);
    U = dpi >= 100 && dpi < 2000 ? clampf(dpi / 195.f, 1, 4) : 1; LW = 256 * U; LH = 56 * U; int mark = 0; text(e, &mark, "", "jmscnc.com");
    static const float white[3] = {.72f, .85f, 1}; double t0 = now(), last = t0, ft = t0, pt = -9; int fr = 0; static float mode, spin; float core = 0;
    while (run) {
        input(); double n0 = now(); float dt = fminf(.1f, n0 - last), t = fmod(n0 - t0, 3600); last = n0; if (++fr, n0 - ft > 5) { LOG("fps %.1f", fr / (n0 - ft)); fr = 0; ft = n0; }
        int W = ANativeWindow_getWidth(win), H = ANativeWindow_getHeight(win); glViewport(0, 0, W, H); float asp = W / (float)H; int tall = asp < 1;
        if (pulseReq) { pulseReq = 0; pt = n0; } float pu = (n0 - pt) / 2.6; if (pu > 1) pu = -1;
        mode = clampf(mode + clampf((spectrum ? 1 : 0) - mode, -dt * .8f, dt * .8f), 0, 1); float m = mode * mode * (3 - 2 * mode); core += (1 - core) * dt * 1.5f; spin += dt * .055f;
        // camera
        if (mode > .999f) { spin = 0; uyaw *= expf(-dt * .4f); } float yaw = mixf(remainderf(spin + uyaw, 6.28318f), (mode > .999f ? uyaw : 0) + .16f * sinf(t * .17f), m), pit = fmaxf(.04f, mixf(tall ? .85f : .40f, tall ? .30f : .17f, m) + upitch), ty = mixf(.75f, 1.25f, m), D = tall ? 15.5f : 10.2f;
        float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pit), cp = cosf(pit), ex = D * sy * cp, ey = ty + D * sp, ez = D * cy * cp;
        float iv[9] = {cy, 0, -sy, -sy * sp, cp, -cy * sp, sy * cp, sp, cy * cp};
        float V[16] = {cy, -sy * sp, sy * cp, 0, 0, cp, sp, 0, -sy, -cy * sp, cy * cp, 0, 0, -ty * cp, -ty * sp - D, 1};
        float fl = 1 / tanf((tall ? 66 : 42) * .0087266f), R[16] = {fl / asp, 0, 0, 0, 0, fl, 0, 0, 0, 0, -1.0033f, -1, 0, 0, -.2003f, 0}, M[16];
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { M[i * 4 + j] = 0; for (int k = 0; k < 4; k++) M[i * 4 + j] += V[i * 4 + k] * R[k * 4 + j]; }
        // networks
        if (demo) demoNets(n0); const In *src = demo ? fake : nets; pthread_mutex_lock(&mu); int id[MAXN], c = 0, link = -1, has6 = 0; for (int i = 0; i < MAXN; i++) { int was = in[i].id; if (src[i].id) in[i] = src[i]; else in[i].id = 0; if (in[i].id && in[i].id != was && in[i].id != o[i].id) { int tx = o[i].tex; memset(&o[i], 0, sizeof(Orb)); o[i].tex = tx; o[i].txt = 1 << 30; o[i].id = in[i].id; o[i].rssi = in[i].rssi; o[i].ang = in[i].id * 2.39996f; } } pthread_mutex_unlock(&mu);
        for (int i = 0; i < MAXN; i++) { Orb *q = &o[i]; if (!q->id) continue; q->al = clampf(q->al + (in[i].id ? dt : -dt), 0, 1); if (!in[i].id && q->al <= 0) { q->id = 0; continue; } id[c++] = i; if (in[i].id) q->rssi = mixf(q->rssi, in[i].rssi, 1 - expf(-dt * 2.2f)); }
        for (int i = 0; i < c; i++) has6 |= in[id[i]].id && band(in[id[i]].freq) == 2; six += (has6 - six) * (1 - expf(-dt * 2)); qsort(id, c, sizeof(int), byRssi); int rk[MAXN]; memcpy(rk, id, sizeof id);
        for (int i = 0; i < c; i++) {
            In *n = &in[id[i]]; Orb *q = &o[id[i]]; int bd = band(n->freq); float s = strength(q->rssi), r = 1.5f + 4 * (1 - s); q->rank = i; q->ang += dt * (.05f + .07f * s); q->flash = fmaxf(0, q->flash - dt * 1.4f);
            float h = bd == 2 ? .20f + .14f * clampf((n->freq - 5925) / 1200.f, 0, 1) : bd == 1 ? .42f + .36f * clampf((n->freq - 5170) / 655.f, 0, 1) : .90f + .24f * clampf((n->freq - 2412) / 50.f, 0, 1);
            for (int k = 0; k < 3; k++) { float f = fmodf(h + (k == 0 ? 1 : k == 1 ? .66667f : .33333f), 1); q->k[k] = .22f + .78f * clampf(fabsf(f * 6 - 3) - 1, 0, 1); }
            q->x = mixf(cosf(q->ang) * r, chanX(n), m); q->y = mixf((.72f + .8f * bd) + .1f * sinf(t * .8f + q->ang * 3), .15f + 3 * s, m) + sinf(m * 3.14159f) * .6f; q->z = mixf(sinf(q->ang) * r, -1.2f + i * .09f, m);
            q->s = mixf(.13f + .30f * s, .07f + .09f * s, m) * (n->conn ? 1.15f : 1) * q->al; if (n->conn && n->id) link = id[i]; if (pu >= 0 && fabsf(hypotf(q->x, q->z) - pu * 9) < .35f) q->flash = 1;
            q->w = M[3] * q->x + M[7] * q->y + M[11] * q->z + M[15]; q->sx = ((M[0] * q->x + M[4] * q->y + M[8] * q->z + M[12]) / q->w * .5f + .5f) * W; q->sy = (.5f - (M[1] * q->x + M[5] * q->y + M[9] * q->z + M[13]) / q->w * .5f) * H; q->sr = q->s * fl / q->w * H * .5f;
        }
        qsort(id, c, sizeof(int), byDepth);
        // draw: sky, reflections, floor, spectrum, link, orbs, labels
        glDisable(GL_BLEND); glUseProgram(P[BG].p); glUniform4f(P[BG].g, t, sy * .6f, asp, 0); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glEnable(GL_BLEND);
        for (int mir = 1; mir >= 0; mir--) {
            if (m > .01f) { float g = clampf((m - .25f) / .75f, 0, 1); glUseProgram(P[RB].p); glUniformMatrix4fv(P[RB].vp, 1, 0, M);
                for (int i = 0; i < c; i++) { In *n = &in[id[i]]; Orb *q = &o[id[i]]; float h = (.15f + 3 * strength(q->rssi)) * g; glUniform4f(P[RB].b, chanX(n), fmaxf(.13f, n->width * perMhz(band(n->freq)) * .5f), mir ? -h : h, -1.2f + q->rank * .09f); glUniform4f(P[RB].k, q->k[0], q->k[1], q->k[2], q->al * g * (mir ? .22f : .8f)); glUniform4f(P[RB].g, t, q->ang, 0, 0); glDrawArrays(GL_TRIANGLE_STRIP, 4, (SEG + 1) * 2); } }
            if (!mir && link >= 0 && m < .99f) { Orb *q = &o[link]; float dx = q->x, dy = q->y - 1.05f, dz = q->z, vx = ex - dx * .5f, vy = ey - 1, vz = ez - dz * .5f, ax = dy * vz - dz * vy, ay = dz * vx - dx * vz, az = dx * vy - dy * vx, l = .13f / fmaxf(.001f, sqrtf(ax * ax + ay * ay + az * az));
                glUseProgram(P[BM].p); glUniformMatrix4fv(P[BM].vp, 1, 0, M); glUniform4f(P[BM].b, q->x, q->y, q->z, 0); glUniform4f(P[BM].c, ax * l, ay * l, az * l, 0); glUniform4f(P[BM].k, q->k[0], q->k[1], q->k[2], (1 - m) * q->al); glUniform4f(P[BM].g, t, 0, 0, 0); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
            glUseProgram(P[OR].p); glUniformMatrix4fv(P[OR].v, 1, 0, V); glUniformMatrix4fv(P[OR].pr, 1, 0, R); glUniformMatrix3fv(P[OR].iv, 1, 0, iv); glUniform1f(P[OR].flip, mir ? -1 : 1);
            float cw = M[7] * 1.05f + M[15], cs = .62f * core * (1 - m) * (1 + .018f * sinf(t * 1.7f)); int did = 0;
            for (int i = 0; i <= c; i++) { Orb *q = i < c ? &o[id[i]] : 0; if (!did && (!q || q->w < cw)) { did = 1; orb(0, 1.05f, 0, cs, white, 1, t * .05f, 0, .9f, mir); } if (q) orb(q->x, q->y, q->z, q->s, q->k, q->al, q->ang * .15f, id[i] == link && !mir ? .9f : 0, .55f + .9f * q->flash + (id[i] == link ? .35f : 0), mir); }
            if (mir) { glUseProgram(P[FL].p); glUniformMatrix4fv(P[FL].vp, 1, 0, M); glUniform4f(P[FL].g, t, m, pu, 0); glUniform3f(P[FL].eye, ex, ey, ez); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
        }
        glUseProgram(P[LB].p); float bx[12][3]; int nb = 0, made = 0;
        for (int j = -1; j < c; j++) { int i = j < 0 ? link : rk[j]; if (i < 0 || (j >= 0 && i == link)) continue; In *n = &in[i]; Orb *q = &o[i]; float hw = fminf(LW, (24 + strlen(n->name) * 11.5f) * U) * .5f, x = clampf(q->sx, hw, W - hw), y = q->sy - q->sr - 26 * U; if (y < 28 * U) y = q->sy + q->sr + 28 * U;
            int show = n->id && n->name[0] && q->al > .5f && nb < 12; for (int k = 0; show && k < nb; k++) if (fabsf(bx[k][0] - x) < bx[k][2] + hw && fabsf(bx[k][1] - y) < 46 * U) show = 0; if (show) { bx[nb][0] = x; bx[nb][1] = y; bx[nb++][2] = hw; }
            q->lab = clampf(q->lab + (show ? dt * 3 : -dt * 4), 0, 1); if (q->lab < .01f) continue; int old = q->txt; if (made && old == 1 << 30) { q->lab = 0; continue; } if (made < 1 || !q->tex) label(e, n, q); made += old != q->txt;
            glBindTexture(GL_TEXTURE_2D, q->tex); glUniform4f(P[LB].b, x / W * 2 - 1, 1 - y / H * 2, LW / (float)W, LH / (float)H); glUniform4f(P[LB].k, 0, 0, 0, q->lab * (i == link ? 1 : clampf(1.35f - q->w / 26, .45f, 1))); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
        glBindTexture(GL_TEXTURE_2D, mark); glUniform4f(P[LB].b, 1 - 132 * U / W, -1 + 62 * U / H, LW / (float)W, LH / (float)H); glUniform4f(P[LB].k, 0, 0, 0, .55f); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (!eglSwapBuffers(d, sf)) break;
    }
    eglMakeCurrent(d, 0, 0, 0); eglDestroyContext(d, cx); eglDestroySurface(d, sf); (*vm)->DetachCurrentThread(vm); return 0;
}

// ---------- activity ----------
static void winNew(ANativeActivity *a, ANativeWindow *w) { win = w; run = awake = 1; pthread_create(&rt, 0, render, 0); }
static void winGone(ANativeActivity *a, ANativeWindow *w) { awake = run = 0; pthread_join(rt, 0); win = 0; }
static void qNew(ANativeActivity *a, AInputQueue *q) { pthread_mutex_lock(&qmu); queue = q; pthread_mutex_unlock(&qmu); }
static void qGone(ANativeActivity *a, AInputQueue *q) { pthread_mutex_lock(&qmu); queue = 0; pthread_mutex_unlock(&qmu); }
static void focus(ANativeActivity *a, int f) {
    if (!f) return; JNIEnv *e = a->env; jobject w = (*e)->CallObjectMethod(e, a->clazz, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, a->clazz), "getWindow", "()Landroid/view/Window;"));
    jobject v = (*e)->CallObjectMethod(e, w, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, w), "getDecorView", "()Landroid/view/View;")); (*e)->CallVoidMethod(e, v, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, v), "setSystemUiVisibility", "(I)V"), 0x1706);
}
JNIEXPORT void ANativeActivity_onCreate(ANativeActivity *a, void *s, size_t z) {
    JNIEnv *e = a->env; act = a; vm = a->vm; a->callbacks->onNativeWindowCreated = winNew; a->callbacks->onNativeWindowDestroyed = winGone; a->callbacks->onInputQueueCreated = qNew; a->callbacks->onInputQueueDestroyed = qGone; a->callbacks->onWindowFocusChanged = focus;
    jclass A = (*e)->GetObjectClass(e, a->clazz), S = (*e)->FindClass(e, "java/lang/String"); jobjectArray p = (*e)->NewObjectArray(e, 2, S, (*e)->NewStringUTF(e, "android.permission.ACCESS_FINE_LOCATION")); (*e)->SetObjectArrayElement(e, p, 1, (*e)->NewStringUTF(e, "android.permission.ACCESS_COARSE_LOCATION"));
    if ((*e)->CallIntMethod(e, a->clazz, (*e)->GetMethodID(e, A, "checkSelfPermission", "(Ljava/lang/String;)I"), (*e)->GetObjectArrayElement(e, p, 0))) (*e)->CallVoidMethod(e, a->clazz, (*e)->GetMethodID(e, A, "requestPermissions", "([Ljava/lang/String;I)V"), p, 1);
    if (wifi) return; pthread_t t; jobject c = (*e)->CallObjectMethod(e, a->clazz, (*e)->GetMethodID(e, A, "getApplicationContext", "()Landroid/content/Context;"));
    wifi = (*e)->NewGlobalRef(e, (*e)->CallObjectMethod(e, c, (*e)->GetMethodID(e, A, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;"), (*e)->NewStringUTF(e, "wifi"))); pthread_create(&t, 0, scanner, 0);
}
