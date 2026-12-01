#include "face_motion.h"

enum {
    SHIFT_X, SHIFT_Y, ROLL_HEAD, EYE_OPEN, LEFT_OPEN, RIGHT_OPEN,
    GAZE_X, GAZE_Y, GAZE_INWARD, BROW_SHIFT,
    MOUTH_OPENING, MOUTH_SPAN, MOUTH_ARC, MOUTH_SLOPE,
    MOTION_FIELDS,
};

typedef struct {
    uint16_t ms;
    int8_t offset[MOTION_FIELDS];
} motion_key_t;

typedef struct {
    const motion_key_t *keys;
    size_t count;
    uint8_t blink_percent;
} motion_track_t;

// Each track starts and ends at the base pose. The times between keyframes
// include the holds, so the animation settles before it starts again.
#define KEY(time, ...) { .ms = (time), .offset = { __VA_ARGS__ } }
#define REST(time) { .ms = (time) }
#define TRACK(name, blink, ...) \
    static const motion_key_t keys_##name[] = { __VA_ARGS__ }; \
    static const motion_track_t track_##name = { \
        keys_##name, sizeof(keys_##name) / sizeof(keys_##name[0]), (blink) \
    }

TRACK(IDLE, 100,
    REST(0),
    KEY(1400, [GAZE_X] = -1),
    REST(2400),
    KEY(3900, [GAZE_X] = 2),
    REST(4800),
    REST(7000),
);

TRACK(ATTEND, 100,
    REST(0),
    KEY(390, [BROW_SHIFT] = -2, [EYE_OPEN] = 1),
    KEY(860, [BROW_SHIFT] = -1, [GAZE_X] = 1),
    REST(1580),
    REST(2800),
);

TRACK(THINK, 100,
    REST(0),
    KEY(520, [GAZE_X] = 1, [GAZE_Y] = -1, [ROLL_HEAD] = 7),
    KEY(1100, [GAZE_X] = -1, [GAZE_Y] = 1, [ROLL_HEAD] = 7),
    KEY(1760, [GAZE_X] = 1, [ROLL_HEAD] = 3),
    REST(2480),
    REST(3800),
);

TRACK(SMILE, 85,
    REST(0),
    KEY(420, [MOUTH_OPENING] = 1, [MOUTH_ARC] = -1),
    KEY(930, [MOUTH_OPENING] = 1),
    REST(1620),
    REST(2450),
);

TRACK(QUIET, 85,
    REST(0),
    KEY(640, [SHIFT_Y] = 1, [GAZE_X] = -1, [GAZE_Y] = 1, [MOUTH_OPENING] = -1),
    KEY(1360, [SHIFT_Y] = 1),
    REST(2590),
    REST(3760),
);

TRACK(ALERT, 85,
    REST(0),
    KEY(180, [BROW_SHIFT] = -1, [EYE_OPEN] = 1, [MOUTH_OPENING] = 1, [SHIFT_Y] = -2, [ROLL_HEAD] = 4),
    KEY(530, [BROW_SHIFT] = -1, [SHIFT_Y] = -1, [ROLL_HEAD] = 2),
    REST(1360),
    REST(2760),
);

TRACK(TILT, 100,
    REST(0),
    KEY(460, [GAZE_X] = -1, [BROW_SHIFT] = -1, [MOUTH_SLOPE] = 1, [ROLL_HEAD] = -9),
    KEY(1050, [GAZE_X] = 1, [MOUTH_SLOPE] = -1, [ROLL_HEAD] = -7),
    REST(1820),
    REST(2820),
);

TRACK(TALK, 100,
    REST(0),
    KEY(150, [MOUTH_OPENING] = 5, [MOUTH_SPAN] = 2, [BROW_SHIFT] = -1),
    KEY(330, [MOUTH_OPENING] = 0, [MOUTH_SPAN] = -2, [ROLL_HEAD] = 2),
    KEY(500, [MOUTH_OPENING] = 6, [MOUTH_SPAN] = -3, [SHIFT_Y] = 1, [ROLL_HEAD] = 3),
    KEY(700, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = 3, [BROW_SHIFT] = -1, [ROLL_HEAD] = 3),
    KEY(845, [MOUTH_OPENING] = -1),
    KEY(1015, [MOUTH_OPENING] = 4, [MOUTH_SPAN] = -2, [BROW_SHIFT] = -2, [ROLL_HEAD] = -3),
    KEY(1210, [MOUTH_OPENING] = 5, [MOUTH_SPAN] = 1),
    KEY(1405, [MOUTH_OPENING] = 0, [MOUTH_SPAN] = -1),
    KEY(1560, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = 2),
    REST(1760),
    REST(2270),
);

TRACK(LISTEN, 100,
    REST(0),
    KEY(420, [GAZE_X] = -1, [BROW_SHIFT] = -1),
    KEY(900, [SHIFT_Y] = 2, [EYE_OPEN] = -2, [GAZE_X] = -1),
    KEY(1200, [EYE_OPEN] = 1),
    REST(1590),
    REST(2960),
);

TRACK(WHISPER, 75,
    REST(0),
    KEY(220, [GAZE_X] = 1, [BROW_SHIFT] = -1),
    KEY(365, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = -2, [GAZE_X] = 1),
    KEY(550, [MOUTH_SPAN] = 1, [GAZE_X] = 1),
    KEY(735, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = -2, [GAZE_X] = 1),
    KEY(1000, [MOUTH_OPENING] = 1),
    REST(1200),
    REST(1990),
);

TRACK(ASK, 100,
    REST(0),
    KEY(350, [BROW_SHIFT] = -2, [EYE_OPEN] = 1, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = -1),
    KEY(830, [BROW_SHIFT] = -1, [MOUTH_OPENING] = 2),
    KEY(1170, [MOUTH_OPENING] = 0, [MOUTH_ARC] = -2),
    REST(1750),
    REST(2930),
);

TRACK(EXPLAIN, 100,
    REST(0),
    KEY(235, [SHIFT_Y] = -1, [BROW_SHIFT] = -2, [MOUTH_OPENING] = 4, [MOUTH_SPAN] = 2),
    KEY(480, [MOUTH_OPENING] = 0, [MOUTH_SPAN] = -1),
    KEY(700, [MOUTH_OPENING] = 3, [EYE_OPEN] = 1),
    KEY(940, [MOUTH_OPENING] = 5, [MOUTH_SPAN] = -3, [SHIFT_Y] = 1),
    KEY(1160, [MOUTH_OPENING] = 1),
    KEY(1390, [SHIFT_Y] = -1, [MOUTH_OPENING] = 5, [MOUTH_SPAN] = 2, [BROW_SHIFT] = -1),
    KEY(1620, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = -2),
    REST(1920),
    REST(2640),
);

TRACK(HESITATE, 80,
    REST(0),
    KEY(360, [GAZE_X] = -2, [MOUTH_SPAN] = -2),
    KEY(880, [GAZE_X] = -1, [GAZE_Y] = -2, [MOUTH_OPENING] = 1),
    KEY(1150, [GAZE_X] = 2, [MOUTH_OPENING] = 2),
    KEY(1390, [GAZE_X] = 2, [MOUTH_SPAN] = -2),
    REST(2030),
    REST(3120),
);

TRACK(NOD, 70,
    REST(0),
    KEY(205, [SHIFT_Y] = 3, [EYE_OPEN] = -3),
    KEY(425, [SHIFT_Y] = -1, [BROW_SHIFT] = -1),
    KEY(650, [SHIFT_Y] = 3, [EYE_OPEN] = -3),
    KEY(870, [SHIFT_Y] = -1),
    REST(1100),
    REST(2380),
);

TRACK(FOCUS, 60,
    REST(0),
    KEY(610, [EYE_OPEN] = -2, [BROW_SHIFT] = 1),
    KEY(1060, [EYE_OPEN] = -2, [BROW_SHIFT] = 1),
    REST(1770),
    REST(2780),
);

TRACK(STARE, 50,
    REST(0),
    KEY(1250, [EYE_OPEN] = -1),
    REST(2470),
    REST(4400),
);

TRACK(LOOK, 90,
    REST(0),
    KEY(1040, [EYE_OPEN] = -1),
    KEY(2210, [EYE_OPEN] = 1),
    REST(3020),
    REST(3880),
);

TRACK(GLANCE, 90,
    REST(0),
    KEY(510, [GAZE_X] = -2),
    KEY(1110, [GAZE_X] = 1, [GAZE_Y] = -1),
    KEY(1510, [GAZE_X] = 1),
    REST(2250),
    REST(3090),
);

TRACK(ROLL, 55,
    REST(0),
    KEY(290, [GAZE_X] = -4, [GAZE_Y] = -3),
    KEY(575, [GAZE_X] = 0, [GAZE_Y] = -6, [EYE_OPEN] = 1, [BROW_SHIFT] = -1),
    KEY(880, [GAZE_X] = 4, [GAZE_Y] = -5),
    KEY(1120, [GAZE_X] = 4, [GAZE_Y] = 0),
    KEY(1590, [EYE_OPEN] = -3, [MOUTH_SPAN] = 2),
    REST(2150),
    REST(3270),
);

TRACK(SCAN, 90,
    REST(0),
    KEY(465, [GAZE_X] = -5, [GAZE_Y] = -1),
    KEY(1050, [GAZE_X] = -5, [GAZE_Y] = 0),
    KEY(1560, [GAZE_X] = 4, [GAZE_Y] = -3),
    KEY(2170, [GAZE_X] = 5, [GAZE_Y] = 1),
    KEY(2770, [GAZE_X] = 1, [GAZE_Y] = 2),
    REST(3420),
    REST(4050),
);

TRACK(SQUINT, 75,
    REST(0),
    KEY(410, [EYE_OPEN] = -3, [BROW_SHIFT] = 1, [MOUTH_SPAN] = -1),
    KEY(1050, [EYE_OPEN] = -2),
    KEY(1530, [EYE_OPEN] = 1),
    REST(2330),
    REST(3060),
);

TRACK(WINK, 55,
    REST(0),
    KEY(250, [LEFT_OPEN] = -9, [BROW_SHIFT] = -1, [MOUTH_ARC] = -2),
    KEY(560, [LEFT_OPEN] = -9, [MOUTH_OPENING] = 1, [MOUTH_ARC] = -1),
    KEY(900, [LEFT_OPEN] = 1),
    REST(1380),
    REST(2530),
);

TRACK(CROSS, 90,
    REST(0),
    KEY(435, [GAZE_INWARD] = 1, [GAZE_Y] = 1),
    KEY(840, [GAZE_INWARD] = 2, [MOUTH_OPENING] = 1, [MOUTH_SPAN] = -1),
    KEY(1300, [GAZE_INWARD] = 1, [GAZE_Y] = -1),
    REST(1830),
    REST(2740),
);

TRACK(GRIN, 80,
    REST(0),
    KEY(400, [MOUTH_OPENING] = 2, [EYE_OPEN] = -2, [MOUTH_SPAN] = 1),
    KEY(850, [MOUTH_OPENING] = 1, [MOUTH_SPAN] = 1, [BROW_SHIFT] = -1),
    REST(1320),
    REST(2510),
);

TRACK(LAUGH, 50,
    REST(0),
    KEY(180, [SHIFT_Y] = 2, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = 1),
    KEY(370, [SHIFT_Y] = -1, [MOUTH_OPENING] = -2, [MOUTH_SPAN] = -1),
    KEY(555, [SHIFT_Y] = 1, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = 1),
    KEY(740, [SHIFT_Y] = -1, [MOUTH_OPENING] = -2, [MOUTH_SPAN] = -1),
    KEY(935, [SHIFT_Y] = 2, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = 1),
    KEY(1170, [MOUTH_OPENING] = -1),
    REST(1490),
    REST(2480),
);

TRACK(GIGGLE, 65,
    REST(0),
    KEY(200, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1, [MOUTH_SPAN] = -1),
    KEY(375, [SHIFT_Y] = -1, [MOUTH_OPENING] = -1),
    KEY(580, [SHIFT_Y] = 2, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = 1),
    KEY(800, [SHIFT_Y] = -1, [MOUTH_OPENING] = -1, [MOUTH_SLOPE] = -1),
    KEY(1010, [MOUTH_OPENING] = 1),
    REST(1320),
    REST(2170),
);

TRACK(EXCITE, 85,
    REST(0),
    KEY(269, [EYE_OPEN] = 1, [BROW_SHIFT] = -2, [MOUTH_OPENING] = 2, [SHIFT_Y] = -1),
    KEY(470, [SHIFT_Y] = 1, [MOUTH_OPENING] = 0, [GAZE_X] = 1),
    KEY(720, [BROW_SHIFT] = -1, [SHIFT_Y] = -1, [MOUTH_OPENING] = 1),
    KEY(1040, [MOUTH_OPENING] = -1),
    REST(1320),
    REST(2040),
);

TRACK(PROUD, 85,
    REST(0),
    KEY(490, [SHIFT_Y] = -2, [EYE_OPEN] = -1, [BROW_SHIFT] = -1, [MOUTH_SLOPE] = -1),
    KEY(1120, [SHIFT_Y] = -2, [GAZE_Y] = -1),
    REST(1760),
    REST(3320),
);

TRACK(SHY, 65,
    REST(0),
    KEY(410, [GAZE_X] = -2, [GAZE_Y] = 1, [EYE_OPEN] = -1, [SHIFT_Y] = 1, [ROLL_HEAD] = -5),
    KEY(970, [GAZE_X] = -2, [GAZE_Y] = 1, [MOUTH_ARC] = -1, [SHIFT_Y] = 2, [ROLL_HEAD] = -7),
    KEY(1550, [GAZE_X] = 1),
    REST(2220),
    REST(3650),
);

TRACK(SOFT, 95,
    REST(0),
    KEY(620, [EYE_OPEN] = -1, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1),
    KEY(1380, [MOUTH_OPENING] = 1, [MOUTH_ARC] = -1),
    REST(2250),
    REST(3370),
);

TRACK(RELIEF, 60,
    REST(0),
    KEY(430, [EYE_OPEN] = -4, [SHIFT_Y] = 1, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = -2),
    KEY(950, [EYE_OPEN] = -3, [SHIFT_Y] = 2, [MOUTH_OPENING] = 1),
    KEY(1600, [EYE_OPEN] = 0, [SHIFT_Y] = 1),
    REST(2340),
    REST(3520),
);

TRACK(PLAY, 80,
    REST(0),
    KEY(265, [GAZE_X] = -1, [LEFT_OPEN] = -5, [BROW_SHIFT] = -1),
    KEY(530, [GAZE_X] = 2, [LEFT_OPEN] = -1, [MOUTH_OPENING] = 2),
    KEY(780, [GAZE_X] = 2, [RIGHT_OPEN] = -3, [MOUTH_SLOPE] = -2),
    KEY(1180, [MOUTH_ARC] = -1),
    REST(1600),
    REST(2630),
);

TRACK(UNAMUSED, 60,
    REST(0),
    KEY(450, [GAZE_X] = -1, [GAZE_Y] = -2),
    KEY(920, [EYE_OPEN] = -2, [GAZE_Y] = -1),
    KEY(1580, [EYE_OPEN] = -3, [MOUTH_OPENING] = -1),
    KEY(2170, [EYE_OPEN] = -1),
    REST(3000),
    REST(4400),
);

TRACK(DRY, 70,
    REST(0),
    KEY(930, [EYE_OPEN] = -2, [GAZE_X] = 1),
    KEY(1460, [EYE_OPEN] = -1, [GAZE_X] = 1),
    REST(2570),
    REST(3890),
);

TRACK(SKEPTIC, 75,
    REST(0),
    KEY(508, [GAZE_X] = -2, [LEFT_OPEN] = -2, [MOUTH_SLOPE] = -1),
    KEY(1090, [GAZE_X] = -2, [BROW_SHIFT] = -1),
    KEY(1830, [GAZE_X] = 1),
    REST(2540),
    REST(3690),
);

TRACK(IRRITATE, 75,
    REST(0),
    KEY(260, [BROW_SHIFT] = 1, [EYE_OPEN] = -2, [GAZE_X] = 2, [MOUTH_SLOPE] = 1),
    KEY(620, [BROW_SHIFT] = 1, [GAZE_X] = 1, [MOUTH_SPAN] = 1),
    KEY(1020, [GAZE_X] = -1, [BROW_SHIFT] = -1),
    REST(1490),
    REST(2500),
);

TRACK(IMPATIENT, 85,
    REST(0),
    KEY(420, [GAZE_X] = -4),
    KEY(870, [GAZE_X] = -5, [MOUTH_OPENING] = 1),
    KEY(1260, [GAZE_X] = 1),
    KEY(1510, [GAZE_X] = -3, [EYE_OPEN] = -3),
    KEY(1820, [GAZE_X] = 0),
    REST(2250),
    REST(2970),
);

TRACK(TEMPER, 70,
    REST(0),
    KEY(540, [BROW_SHIFT] = 1, [EYE_OPEN] = -2, [MOUTH_OPENING] = 1),
    KEY(1150, [BROW_SHIFT] = 1, [GAZE_Y] = 1),
    REST(1830),
    REST(2860),
);

TRACK(FURY, 65,
    REST(0),
    KEY(230, [SHIFT_Y] = 1, [MOUTH_OPENING] = 2, [BROW_SHIFT] = 1),
    KEY(475, [SHIFT_Y] = -1, [MOUTH_OPENING] = -1, [EYE_OPEN] = 1),
    KEY(740, [SHIFT_Y] = 1, [MOUTH_OPENING] = 2, [BROW_SHIFT] = 1),
    KEY(1010, [MOUTH_OPENING] = 1),
    REST(1470),
    REST(2380),
);

TRACK(RECOIL, 75,
    REST(0),
    KEY(370, [SHIFT_X] = 2, [SHIFT_Y] = -1, [GAZE_X] = -1, [EYE_OPEN] = -2, [MOUTH_SLOPE] = 1),
    KEY(825, [SHIFT_X] = 1, [GAZE_X] = -2, [MOUTH_SPAN] = -1),
    KEY(1350, [SHIFT_X] = 1),
    REST(1990),
    REST(3050),
);

TRACK(REALIZE, 75,
    REST(0),
    KEY(335, [SHIFT_Y] = -1, [EYE_OPEN] = 2, [BROW_SHIFT] = -2, [MOUTH_OPENING] = 4),
    KEY(735, [EYE_OPEN] = 1, [BROW_SHIFT] = -1, [MOUTH_OPENING] = 2),
    KEY(1180, [MOUTH_OPENING] = 1, [MOUTH_SPAN] = 3, [MOUTH_ARC] = -3),
    KEY(1880, [MOUTH_ARC] = -1),
    REST(2720),
    REST(3510),
);

TRACK(SHOCK, 45,
    REST(0),
    KEY(360, [GAZE_Y] = -1, [EYE_OPEN] = 1),
    KEY(1220, [EYE_OPEN] = -1),
    REST(2520),
    REST(4310),
);

TRACK(STARTLE, 55,
    REST(0),
    KEY(180, [SHIFT_Y] = -2, [EYE_OPEN] = 4, [BROW_SHIFT] = -3, [MOUTH_OPENING] = 4, [SHIFT_X] = -1, [ROLL_HEAD] = -5),
    KEY(445, [SHIFT_Y] = -1, [EYE_OPEN] = 2, [BROW_SHIFT] = -2, [MOUTH_OPENING] = 3, [ROLL_HEAD] = 3),
    KEY(730, [MOUTH_OPENING] = 1),
    REST(1460),
    REST(3200),
);

TRACK(NERVOUS, 95,
    REST(0),
    KEY(285, [GAZE_X] = -2, [GAZE_Y] = -1, [BROW_SHIFT] = -1),
    KEY(540, [GAZE_X] = 3, [EYE_OPEN] = -1, [MOUTH_SPAN] = 1),
    KEY(855, [GAZE_X] = 1, [EYE_OPEN] = 1),
    KEY(1140, [GAZE_X] = -2, [GAZE_Y] = 1, [MOUTH_SPAN] = -1),
    REST(1640),
    REST(2430),
);

TRACK(SHUDDER, 80,
    REST(0),
    KEY(200, [SHIFT_X] = 2, [MOUTH_OPENING] = 2),
    KEY(400, [SHIFT_X] = -2, [MOUTH_OPENING] = -1),
    KEY(625, [SHIFT_X] = 2, [EYE_OPEN] = -2, [MOUTH_OPENING] = 2),
    KEY(835, [SHIFT_X] = -1),
    KEY(1130, [EYE_OPEN] = -2, [SHIFT_Y] = 1),
    REST(1640),
    REST(2690),
);

TRACK(DIZZY, 60,
    REST(0),
    KEY(360, [GAZE_X] = 2, [GAZE_Y] = -2, [GAZE_INWARD] = 2, [SHIFT_Y] = -1, [ROLL_HEAD] = 7),
    KEY(740, [GAZE_X] = 1, [GAZE_Y] = 2, [GAZE_INWARD] = -2, [MOUTH_SLOPE] = 2, [ROLL_HEAD] = 9),
    KEY(1100, [GAZE_X] = -3, [GAZE_Y] = 1, [GAZE_INWARD] = 1, [SHIFT_Y] = 1, [ROLL_HEAD] = -6),
    KEY(1490, [GAZE_Y] = -2, [GAZE_INWARD] = 2, [MOUTH_SLOPE] = -1, [ROLL_HEAD] = -8),
    REST(1850),
    REST(2310),
);

TRACK(WORRY, 90,
    REST(0),
    KEY(540, [GAZE_X] = -1, [GAZE_Y] = 1, [BROW_SHIFT] = -1, [MOUTH_OPENING] = 1),
    KEY(1020, [GAZE_X] = -2, [GAZE_Y] = 1, [MOUTH_OPENING] = -1),
    KEY(1630, [GAZE_X] = 1, [MOUTH_SPAN] = 1),
    REST(2220),
    REST(3330),
);

TRACK(POUT, 75,
    REST(0),
    KEY(460, [MOUTH_ARC] = 1, [MOUTH_OPENING] = 1, [MOUTH_SPAN] = -1, [BROW_SHIFT] = -1),
    KEY(1150, [SHIFT_Y] = 1, [GAZE_Y] = 1, [MOUTH_OPENING] = 1),
    KEY(1930, [GAZE_Y] = 1),
    REST(2560),
    REST(3820),
);

TRACK(EXHALE, 60,
    REST(0),
    KEY(460, [SHIFT_Y] = 1, [EYE_OPEN] = -3, [MOUTH_OPENING] = 2),
    KEY(1010, [SHIFT_Y] = 2, [EYE_OPEN] = -2, [MOUTH_SPAN] = -2, [MOUTH_OPENING] = 2),
    KEY(1650, [SHIFT_Y] = 2, [EYE_OPEN] = -1),
    REST(2360),
    REST(3800),
);

TRACK(SOB, 45,
    REST(0),
    KEY(205, [SHIFT_Y] = 1, [EYE_OPEN] = -2, [MOUTH_OPENING] = 2, [BROW_SHIFT] = -1),
    KEY(425, [SHIFT_Y] = -1, [EYE_OPEN] = -1, [MOUTH_OPENING] = 0),
    KEY(665, [SHIFT_Y] = 1, [EYE_OPEN] = -2, [MOUTH_OPENING] = 2, [BROW_SHIFT] = -1),
    KEY(895, [MOUTH_OPENING] = -1),
    KEY(1160, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1),
    REST(1550),
    REST(2390),
);

TRACK(DROWSY, 0,
    REST(0),
    KEY(590, [EYE_OPEN] = -3, [SHIFT_Y] = 1, [ROLL_HEAD] = 4),
    KEY(1280, [EYE_OPEN] = -5, [SHIFT_Y] = 3, [ROLL_HEAD] = 8),
    KEY(1680, [EYE_OPEN] = -4, [SHIFT_Y] = 2, [ROLL_HEAD] = 6),
    KEY(2110, [EYE_OPEN] = 1, [SHIFT_Y] = -1),
    KEY(2440, [EYE_OPEN] = 1),
    REST(3080),
    REST(4090),
);

TRACK(YAWN, 0,
    REST(0),
    KEY(460, [SHIFT_Y] = 1, [EYE_OPEN] = -3, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = 2, [ROLL_HEAD] = 2),
    KEY(1010, [EYE_OPEN] = -6, [MOUTH_OPENING] = 6, [MOUTH_SPAN] = 3, [BROW_SHIFT] = 1, [ROLL_HEAD] = -4),
    KEY(1470, [EYE_OPEN] = -6, [MOUTH_OPENING] = 6, [MOUTH_SPAN] = 3, [ROLL_HEAD] = -4),
    KEY(2090, [SHIFT_Y] = 1, [EYE_OPEN] = -3, [MOUTH_OPENING] = 2, [MOUTH_SPAN] = 1),
    REST(2480),
    REST(3950),
);

TRACK(SLEEP, 0,
    REST(0),
    KEY(1150, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = 1, [SHIFT_Y] = -1, [ROLL_HEAD] = -2),
    KEY(1760, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = 1, [SHIFT_Y] = -1, [ROLL_HEAD] = -2),
    KEY(2610, [MOUTH_OPENING] = 1, [SHIFT_Y] = 1),
    REST(3580),
    REST(4270),
);

TRACK(SIGH, 60,
    REST(0),
    KEY(540, [EYE_OPEN] = -2, [MOUTH_OPENING] = 3, [MOUTH_SPAN] = -2),
    KEY(1040, [EYE_OPEN] = -4, [SHIFT_Y] = 2, [MOUTH_OPENING] = 4, [MOUTH_SPAN] = -3),
    KEY(1660, [EYE_OPEN] = -3, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1),
    REST(2290),
    REST(3690),
);

TRACK(AWE, 45,
    REST(0),
    KEY(430, [GAZE_Y] = -2, [EYE_OPEN] = 1, [BROW_SHIFT] = -1, [MOUTH_OPENING] = 1),
    KEY(1100, [GAZE_Y] = -3, [MOUTH_OPENING] = 2),
    KEY(1620, [GAZE_X] = 1, [GAZE_Y] = -2, [MOUTH_OPENING] = 1),
    REST(2360),
    REST(3780),
);

TRACK(JOY_SAD, 85,
    REST(0),
    KEY(300, [EYE_OPEN] = -2, [GAZE_Y] = 2, [MOUTH_ARC] = 2),
    KEY(670, [BROW_SHIFT] = -1, [LEFT_OPEN] = -1, [MOUTH_ARC] = -2),
    KEY(1020, [GAZE_Y] = 1, [MOUTH_SPAN] = 1, [MOUTH_ARC] = -2),
    REST(1660),
    REST(2740),
);

TRACK(SLACKING, 75,
    REST(0),
    KEY(240, [GAZE_X] = -5, [GAZE_Y] = 1),
    KEY(620, [GAZE_X] = -6, [GAZE_Y] = 1, [SHIFT_X] = -1, [MOUTH_ARC] = -1, [ROLL_HEAD] = -7),
    KEY(1050, [GAZE_X] = -6, [GAZE_Y] = 1, [SHIFT_X] = -1, [MOUTH_ARC] = -1, [ROLL_HEAD] = -7),
    KEY(1380, [GAZE_X] = 6, [GAZE_Y] = 1, [SHIFT_X] = 1, [MOUTH_ARC] = -1, [ROLL_HEAD] = 4),
    KEY(1900, [GAZE_X] = 6, [GAZE_Y] = 1, [SHIFT_X] = 1, [MOUTH_ARC] = -1, [ROLL_HEAD] = 7),
    KEY(2160, [EYE_OPEN] = 5, [BROW_SHIFT] = -4, [GAZE_Y] = -2, [MOUTH_ARC] = 3, [MOUTH_SLOPE] = 1),
    KEY(3030, [EYE_OPEN] = 5, [BROW_SHIFT] = -4, [GAZE_Y] = -2, [MOUTH_ARC] = 3, [MOUTH_SLOPE] = 1),
    KEY(3500, [LEFT_OPEN] = -3, [GAZE_X] = 2, [GAZE_Y] = 1, [MOUTH_OPENING] = 2, [MOUTH_ARC] = -3, [ROLL_HEAD] = -5),
    KEY(3900, [LEFT_OPEN] = -3, [GAZE_X] = 2, [GAZE_Y] = 1, [MOUTH_OPENING] = 1, [MOUTH_ARC] = -3, [ROLL_HEAD] = -5),
    REST(4870),
    REST(5640),
);

TRACK(SPACING_OUT, 85,
    REST(0),
    KEY(1490, [GAZE_X] = 1, [GAZE_Y] = 1, [EYE_OPEN] = -1),
    KEY(2850, [GAZE_X] = 2, [GAZE_Y] = 1, [EYE_OPEN] = -2, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1, [ROLL_HEAD] = 3),
    KEY(4280, [GAZE_X] = 2, [GAZE_Y] = 1, [EYE_OPEN] = -2, [SHIFT_Y] = 1, [MOUTH_OPENING] = 1, [ROLL_HEAD] = 3),
    KEY(6250, [GAZE_X] = -2, [GAZE_Y] = 1, [EYE_OPEN] = -1),
    REST(7660),
    REST(8330),
);

static const motion_track_t *const tracks[PANEL_FACE_COUNT] = {
#define PANEL_FACE(id, command, label, group, motion) [PANEL_FACE_##id] = &track_##motion,
#include "panel_face_catalog.def"
#undef PANEL_FACE
};

static int blend_offset(int a, int b, float t)
{
    float value = a + (b - a) * t;
    return (int)(value + (value < 0 ? -0.5f : 0.5f));
}

face_rig_target_t face_motion_target(panel_face_expression_t expression, int64_t elapsed_us)
{
    const motion_track_t *track = tracks[expression];
    const motion_key_t *keys = track->keys;
    unsigned time = (elapsed_us / 1000) % keys[track->count - 1].ms;
    size_t next = 1;
    while (time >= keys[next].ms) {
        ++next;
    }
    const motion_key_t *from = &keys[next - 1];
    const motion_key_t *to = &keys[next];
    float t = (float)(time - from->ms) / (to->ms - from->ms);
    t = t * t * (3.0f - 2.0f * t);

    int offset[MOTION_FIELDS];
    for (size_t field = 0; field < MOTION_FIELDS; ++field) {
        offset[field] = blend_offset(from->offset[field], to->offset[field], t);
    }

    face_rig_target_t pose = {
        .local = expression_art[expression],
        .head = { offset[SHIFT_X], offset[SHIFT_Y], offset[ROLL_HEAD] },
    };
    for (int side = 0; side < 2; ++side) {
        int8_t *eye = pose.local.eyes[side];
        eye[EYE_HEIGHT] += offset[EYE_OPEN] + offset[side == 0 ? LEFT_OPEN : RIGHT_OPEN];
        if (eye[EYE_HEIGHT] < 0) {
            eye[EYE_HEIGHT] = 0;
        }
        eye[PUPIL_X] += offset[GAZE_X] + (side == 0 ? offset[GAZE_INWARD] : -offset[GAZE_INWARD]);
        eye[PUPIL_Y] += offset[GAZE_Y];
        eye[BROW_Y] += offset[BROW_SHIFT];
    }
    pose.local.mouth[MOUTH_OPEN] += offset[MOUTH_OPENING];
    pose.local.mouth[MOUTH_WIDTH] += offset[MOUTH_SPAN];
    pose.local.mouth[MOUTH_CURVE] += offset[MOUTH_ARC];
    pose.local.mouth[MOUTH_TILT] += offset[MOUTH_SLOPE];
    return pose;
}

float face_motion_blink_weight(panel_face_expression_t expression)
{
    return tracks[expression]->blink_percent * 0.01f;
}
