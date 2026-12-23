// Default button codes (9-byte FB frames). They can be changed from the web page
// (Dépannage → Touches) and are then stored in the module: see keys.h.
// Since 3.7.0 the defaults are the codes of the ML700 panel measured on this spa (GL8000, 2026-12-02):
// header fb 06 64 d4 06 00, then the key, its complement and the check byte. Echo sent back by the spa in ().
#define DEF_COMMAND_UP          "fb0664d4060001fe52" // Warm (01)
#define DEF_COMMAND_DOWN        "fb0664d4060002fd64" // Cool (02)
#define DEF_COMMAND_TIME        "fb0664d4060003fc76" // Time (05)
#define DEF_COMMAND_CHANGE_MODE "fb0664d4060004fb08" // Mode/Prog (08)
#define DEF_COMMAND_AUX         "fb06034306000af57a" // Blower (10): key 0A with the ML400 header 034306 (tested 2026-12-23); with 64d406 or 03450e the board starts pump 3 (switch B6 ON)
#define DEF_COMMAND_JET1        "fb0664d4060006f92c" // Jets 1 (0b)
#define DEF_COMMAND_JET2        "fb0664d4060007f83e" // Jets 2 (0c)
#define DEF_COMMAND_JET3        "fb0664d406000af5f4" // Jets 3 (0d); code 08 does the same
#define DEF_COMMAND_LIGHT       "fb0664d406000bf4e6" // Light (12); code 09 also switches the light (14)
#define COMMAND_EMPTY           "fb0603450e0000ff74"

#define DEF_COMMAND_INVERT      "fb0664d406000df28a" // ML700 code 0D: turns the display upside down (tested 2026-12-02, echo 09)
enum KeyId { K_UP, K_DOWN, K_MODE, K_LIGHT, K_JET1, K_JET2, K_JET3, K_AUX, K_TIME, K_INVERT, K_COUNT };
extern String keyCode[K_COUNT];
#define COMMAND_UP          keyCode[K_UP]
#define COMMAND_DOWN        keyCode[K_DOWN]
#define COMMAND_TIME        keyCode[K_TIME]
#define COMMAND_CHANGE_MODE keyCode[K_MODE]
#define COMMAND_AUX         keyCode[K_AUX]
#define COMMAND_JET1        keyCode[K_JET1]
#define COMMAND_JET2        keyCode[K_JET2]
#define COMMAND_JET3        keyCode[K_JET3]
#define COMMAND_LIGHT       keyCode[K_LIGHT]
#define COMMAND_INVERT      keyCode[K_INVERT]

// Std;Eco;Sleep
#define MODE_IDX_STD 0
#define MODE_IDX_ECO 1
#define MODE_IDX_SLP 2

#ifdef PUMP1_DUAL_SPEED
#define PUMP1_STATE_HIGH 2
#else
#define PUMP1_STATE_HIGH 1
#endif 

#ifdef PUMP2_DUAL_SPEED
#define PUMP2_STATE_HIGH 2
#else
#define PUMP2_STATE_HIGH 1
#endif 

#ifdef AUX_DUAL_SPEED
#define AUX_STATE_HIGH 2
#else
#define AUX_STATE_HIGH 1
#endif 
