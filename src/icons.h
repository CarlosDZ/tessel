#ifndef TESSEL_ICONS_H
#define TESSEL_ICONS_H

#include <stdint.h>

#define ICON_EYE 0xF0208u
#define ICON_EYE_OFF 0xF0209u
#define ICON_LOCK 0xF033Eu
#define ICON_LOCK_OPEN 0xF033Fu
#define ICON_LOOP 0xF0456u
#define ICON_CHECK 0xF012Cu
#define ICON_BOX_ON 0xF0132u
#define ICON_BOX_OFF 0xF0131u
#define ICON_PAUSE 0xF03E4u

uint32_t icon_act(int act);
uint32_t icon_group(int group);

#endif
