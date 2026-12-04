/* joycon.h - use Nintendo Switch and Switch 2 controllers from plain C.
 *
 *   jc_hub *hub = jc_create();
 *   while (running) {
 *       int ids[8];
 *       int count;
 *       jc_update(hub);
 *       count = jc_list(hub, ids, 8);
 *       for (int i = 0; i < count; i++) {
 *           jc_state s;
 *           if (jc_get_state(hub, ids[i], &s) && (s.buttons & JC_A)) { ... }
 *       }
 *   }
 *   jc_destroy(hub);
 *
 * Call every function from the same thread. Input is read in the background, so nothing here waits
 * for a controller.
 */
#ifndef JOYCON_H
#define JOYCON_H

#include <stdint.h>

#if defined(_WIN32) && defined(JOYCON_BUILDING)
#define JC_API __declspec(dllexport)
#elif defined(_WIN32)
#define JC_API __declspec(dllimport)
#else
#define JC_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct jc_hub jc_hub;

typedef enum jc_type {
	JC_UNKNOWN = 0,
	JC_JOYCON1_LEFT,
	JC_JOYCON1_RIGHT,
	JC_PRO1,
	JC_JOYCON2_LEFT,
	JC_JOYCON2_RIGHT,
	JC_PRO2
} jc_type;

/* Bits in jc_state.buttons */
enum {
	JC_A       = 1 << 0,
	JC_B       = 1 << 1,
	JC_X       = 1 << 2,
	JC_Y       = 1 << 3,
	JC_UP      = 1 << 4,
	JC_DOWN    = 1 << 5,
	JC_LEFT    = 1 << 6,
	JC_RIGHT   = 1 << 7,
	JC_L       = 1 << 8,
	JC_R       = 1 << 9,
	JC_ZL      = 1 << 10,
	JC_ZR      = 1 << 11,
	JC_MINUS   = 1 << 12,
	JC_PLUS    = 1 << 13,
	JC_HOME    = 1 << 14,
	JC_CAPTURE = 1 << 15,
	JC_LSTICK  = 1 << 16,
	JC_RSTICK  = 1 << 17,
	JC_SL      = 1 << 18,
	JC_SR      = 1 << 19,
	JC_C       = 1 << 20, /* Joy-Con 2 (R) */
	JC_GL      = 1 << 21, /* Pro Controller 2 */
	JC_GR      = 1 << 22  /* Pro Controller 2 */
};

typedef struct jc_vec3 { float x, y, z; } jc_vec3;
typedef struct jc_quat { float w, x, y, z; } jc_quat;
typedef struct jc_color { uint8_t r, g, b; } jc_color;

/* Motion axes: X = right, Y = up (out of the face buttons), Z = toward the player. */
typedef struct jc_state {
	jc_type type;
	uint32_t buttons;

	float left_x, left_y;   /* sticks, -1..1, no deadzone */
	float right_x, right_y;

	jc_vec3 gyro;           /* degrees per second */
	jc_vec3 accel;          /* in g, includes gravity */
	jc_vec3 gravity;        /* which way is down, about (0,-1,0) when flat */
	jc_vec3 linear_accel;   /* in g, without gravity: good for detecting shakes */
	jc_quat orientation;    /* slowly drifts sideways, so use it relative to a recenter */

	int64_t mouse_x;        /* Joy-Con 2 mouse sensor, total counts since connecting */
	int64_t mouse_y;

	int battery;            /* 0 (empty) .. 4 (full) */
	int charging;           /* 0 or 1 */

	int has_colors;         /* 0 if the colors couldn't be read */
	jc_color body_color;
	jc_color button_color;
} jc_state;

/* Returns NULL if the library can't start. */
JC_API jc_hub *jc_create(void);

/* Stops rumble and disconnects everything. */
JC_API void jc_destroy(jc_hub *hub);

/* Finds new controllers and drops lost ones. Call it every frame. */
JC_API void jc_update(jc_hub *hub);

/* Fills ids with up to max connected controllers and returns how many there are. An id stays the same
 * until that controller disconnects. */
JC_API int jc_list(const jc_hub *hub, int *ids, int max);

/* The functions below return 1 on success, or 0 if that controller is gone. */
JC_API int jc_get_state(const jc_hub *hub, int id, jc_state *out);

/* Keeps going until you change it. All zeros stops it. Amplitudes are 0..1.
 * A good start: high_hz 320, low_hz 160. */
JC_API int jc_set_rumble(jc_hub *hub, int id, float high_hz, float high_amp, float low_hz, float low_amp);

/* Lowest four bits = the four player lights. */
JC_API int jc_set_lights(jc_hub *hub, int id, int mask);

/* Clears the orientation and gyro calibration. */
JC_API int jc_reset_motion(jc_hub *hub, int id);

JC_API const char *jc_type_name(jc_type type);

#ifdef __cplusplus
}
#endif

#endif
