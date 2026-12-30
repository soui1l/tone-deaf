// The version, in one place: the exe, its installer and the Apps & features entry all read it from here.
#if defined(DASH)   // paint's dashboard (src/dashmain.cpp), also a program of its own
#define TD_NAME        "paint dashboard"
#define TD_FILE        "paint-dashboard"
#define TD_VERSION     1,1,2,0
#define TD_VERSION_STR "1.1.2"
#elif defined(PAINT)   // paint, the clip bot, is a program of its own (src/paint.cpp): its version moves without tone deaf's
#define TD_NAME        "paint"
#define TD_FILE        "paint"
#define TD_VERSION     1,3,5,0
#define TD_VERSION_STR "1.3.5"
#else
#define TD_NAME        "tone deaf"
#define TD_FILE        "tone-deaf"
#define TD_VERSION     0,3,26,0
#define TD_VERSION_STR "0.3.26"
#endif
