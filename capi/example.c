/* Prints what every connected controller is doing, for 30 seconds. Hold A or Down to feel rumble.
 *
 * Windows (Developer Command Prompt):  cl example.c joycon.lib
 * Linux:                               gcc example.c -L. -ljoycon -Wl,-rpath,. -o example
 */
#include "joycon.h"

#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
static void wait_ms(int ms) { Sleep(ms); }
#else
#include <unistd.h>
static void wait_ms(int ms) { usleep(ms * 1000); }
#endif

int main(void)
{
	int frame;
	jc_hub *hub = jc_create();
	if (!hub) {
		printf("Could not start\n");
		return 1;
	}
	printf("Looking for controllers...\n");

	for (frame = 0; frame < 300; frame++) {
		int ids[8], count, i;
		jc_update(hub);
		count = jc_list(hub, ids, 8);

		for (i = 0; i < count; i++) {
			jc_state s;
			int pressed;
			if (!jc_get_state(hub, ids[i], &s))
				continue;
			pressed = (s.buttons & (JC_A | JC_DOWN)) != 0;
			jc_set_rumble(hub, ids[i], 320.f, pressed ? 0.4f : 0.f, 160.f, pressed ? 0.4f : 0.f);
			printf("#%d %-18s buttons %06X  stick %+.2f %+.2f  gyro %+6.0f %+6.0f %+6.0f  battery %d/4\n",
				ids[i], jc_type_name(s.type), (unsigned)s.buttons, s.left_x + s.right_x, s.left_y + s.right_y,
				s.gyro.x, s.gyro.y, s.gyro.z, s.battery);
		}
		wait_ms(100);
	}

	jc_destroy(hub);
	return 0;
}
