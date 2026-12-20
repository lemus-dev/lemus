"""The Kawai R-100's top panel and rear, measured from photos (private/r100/docs/photos, README there).

    measure.py            prints panel.json (mm, origin the case's top-left corner seen from above,
                          x right, y toward the front)

Then front.py --write straightens the front's print and sets its colours, and rear.py --write puts in
the rear, measured again from three photos together (the rear() here is the first reading, from one
photo, up to 8 mm out).

Every number below is a pixel measurement taken off a photo (the comment on each block says which
photo and how), or a constant with its source. Nothing is placed by eye.

Photos (sizes in the photos README):
  T1  r100-top-afz6262465.jpg  4032x2268  the geometry: the whole unit from above, front lip included
  T3  r100-top-afz2202378.jpg  5312x2988  the legends, the lit LCD (its character pitch), faint print
  RE  r100-rear-afz6946003.jpg 3024x3024  the rear, straight on (layout); labels checked on
      r100-rear-afz2576135.jpg and r100-rear-left-afz6946004.jpg
  SI  r100-side-afz6946008.jpg 3024x3024  the left side, straight on (the wedge profile)

Method:
  1. T1's camera from one rectangle on the panel's slope: the case's left and right silhouettes, the
     orange strip's top edge and the crease where the slope meets the black front bevel. The lens is
     assumed (a phone's 26 mm-equivalent: f = 2912 px for 4032 px): one photo of one rectangle gives
     its aspect only with f known. For f from 2060 px (what the rectangle's right angle alone implies)
     to 3200 px the case's depth moves from 285.9 to 290.4 mm and the width by 0.3 mm.
  2. The scale from T3's lit LCD: a standard 16 x 2 module, 3.55 mm a character. The window's
     opening is 17.24 pitches wide there; corrected for the LCD lying below the opening's edge (the
     depth from the opening's visible rear wall in T1), it is the opening's true width, and T1 gives
     the opening as a fraction of the case's width.
  3. Points on the slope map through T1's camera onto the slope's plane; raised parts (keys, pads,
     LEDs) are mapped at their height above it. The rear section (behind the bend) is a second plane,
     level, meeting the slope at the bend; the side photo gives the slope (8.0 deg), and the plan
     depths of the parts T1 can't see (the leaning rear face, the front bevel), scaled by the depth T1
     measures between the case's rear edge and the crease.
  4. T3's print maps onto T1 by a homography fitted on the print itself (box centres of the lines
     found in both photos); used for the knobs and for print that is lost in T1's glare.
  5. Plan = the slope's surface coordinates, with depths along the slope times cos 8 deg.
"""
import json
import math

import numpy as np

F_T1 = 2912.0               # px, assumed: 26 mm-equivalent lens on the 4032 px frame
PP_T1 = (2016.0, 1134.0)    # principal point: the frame's centre
F_T3 = 2912.0 * 5312 / 4032 # px, the same lens assumed for T3's 5312 px frame
LCD_PITCH = 3.55            # mm a character, standard 16 x 2 module (HD44780 class)
LCD_CHAR = (2.95, 5.55)     # mm, a character's 5 x 8 cell (standard module)
LCD_ROW_PITCH = 5.95        # mm, standard module
SLOPE_DEG = None            # from the side photo below

# ================================================================ T1 (geometry photo) measurements
# the case's left and right silhouettes (x at rows; right: G-(R+B)/2 channel, the background is green),
# the crease (slope -> black bevel, strongest edge down columns), the orange strip's top and bottom edges
# QUADS: top faces (TL, TR, BR, BL), threshold at 18 % below each face's interior level
# LEDS_PX: T1 LED centroids (Gaussian-smoothed blobs); LEDS_PX3: the same in T3
# PRINT: lines of print: T1 box (per line: the print mask inside the T3 box mapped by the print homography,
#   cut at the emptiest row between stacked lines; None = lost in T1's glare, mapped from T3) and the T3 box
# NOTE_LINE: the orange rule's row centroid per column; NOTES_PX: orange symbols (the rule's rows masked)
# STRIP_DIGITS_PX: the strip's dark digits; RULES_PX: white rules (x0, y0, x1, y1, thickness px), line fits
CASE_L = [(453.0, 450.0), (439.9, 550.0), (427.3, 650.0), (414.8, 750.0), (402.7, 850.0), (390.3, 950.0), (378.0, 1050.0), (365.6, 1150.0), (353.3, 1250.0), (341.2, 1350.0), (329.2, 1450.0), (317.4, 1550.0), (305.4, 1650.0), (293.0, 1750.0), (281.5, 1850.0), (269.5, 1950.0), (257.3, 2050.0)]
CASE_R = [(3796.3, 1100.0), (3813.4, 1200.0), (3830.1, 1300.0), (3847.8, 1400.0), (3863.2, 1500.0), (3880.2, 1600.0), (3896.1, 1700.0), (3912.8, 1800.0), (3928.9, 1900.0), (3946.7, 2000.0)]
CREASE = [(700.0, 2155.6), (900.0, 2150.9), (1100.0, 2148.9), (1300.0, 2146.5), (1500.0, 2144.7), (1700.0, 2142.1), (1900.0, 2139.1), (2100.0, 2136.7), (2300.0, 2135.3), (2500.0, 2132.1), (2700.0, 2129.3), (2900.0, 2126.5), (3100.0, 2123.2), (3300.0, 2120.2)]
STRIP_TOP = [(900.0, 1367.8), (990.0, 1366.2), (1080.0, 1364.4), (1170.0, 1362.6), (1260.0, 1360.7), (1350.0, 1358.4), (1440.0, 1356.4), (1530.0, 1354.3), (1620.0, 1352.6), (1710.0, 1350.8), (1800.0, 1349.0), (1890.0, 1348.0), (1980.0, 1346.4), (2070.0, 1344.9), (2160.0, 1343.6), (2250.0, 1342.4), (2340.0, 1341.8), (2430.0, 1340.7), (2520.0, 1338.9), (2610.0, 1338.3), (2700.0, 1337.4), (2790.0, 1336.5)]
STRIP_BOT = [(900.0, 1397.8), (990.0, 1395.9), (1080.0, 1394.6), (1170.0, 1392.4), (1260.0, 1390.6), (1350.0, 1388.5), (1440.0, 1386.5), (1530.0, 1384.0), (1620.0, 1382.3), (1710.0, 1380.2), (1800.0, 1378.7), (1890.0, 1376.9), (1980.0, 1375.9), (2070.0, 1374.5), (2160.0, 1373.0), (2250.0, 1372.4), (2340.0, 1370.9), (2430.0, 1369.5), (2520.0, 1368.8), (2610.0, 1367.9), (2700.0, 1367.0), (2790.0, 1367.1)]
QUADS = {
    'group': [(570.5, 920.6), (645.3, 915.9), (641.3, 988.7), (566.0, 992.4)],
    'multi': [(540.6, 1208.6), (621.4, 1205.7), (609.6, 1281.8), (534.5, 1284.0)],
    'inst': [(513.2, 1482.1), (592.3, 1478.9), (586.4, 1558.6), (507.3, 1561.0)],
    'erase': [(476.2, 1880.1), (559.6, 1878.8), (550.7, 1963.3), (467.4, 1964.7)],
    'rocker1': [(944.2, 1142.4), (1003.5, 1141.0), (991.0, 1341.7), (930.2, 1343.2)],
    'rocker2': [(1204.5, 1137.6), (1264.9, 1136.3), (1254.9, 1337.2), (1193.6, 1338.4)],
    'rocker3': [(1465.1, 1132.8), (1524.9, 1132.1), (1519.9, 1331.7), (1459.6, 1332.9)],
    'rocker4': [(1720.9, 1128.1), (1779.9, 1127.0), (1778.8, 1326.2), (1718.6, 1327.1)],
    'rocker5': [(1977.3, 1124.2), (2036.0, 1123.2), (2041.0, 1322.3), (1981.1, 1323.5)],
    'rocker6': [(2234.3, 1119.8), (2293.0, 1119.1), (2302.3, 1318.5), (2242.7, 1319.3)],
    'rocker7': [(2491.7, 1116.2), (2551.1, 1115.5), (2563.7, 1316.7), (2503.3, 1315.7)],
    'rocker8': [(2752.9, 1112.6), (2812.0, 1111.1), (2830.0, 1314.2), (2770.0, 1312.0)],
    'pad0': [(830.3, 1622.6), (1051.8, 1619.0), (1036.4, 1843.5), (814.9, 1846.1)],
    'pad1': [(1098.1, 1618.0), (1318.3, 1612.3), (1309.8, 1837.0), (1086.8, 1840.8)],
    'pad2': [(1368.2, 1613.1), (1587.5, 1607.2), (1584.5, 1833.3), (1360.2, 1838.3)],
    'pad3': [(1637.6, 1607.5), (1855.3, 1603.3), (1856.5, 1829.1), (1633.1, 1833.7)],
    'pad4': [(1905.5, 1602.6), (2123.4, 1598.3), (2130.2, 1823.4), (1908.6, 1827.7)],
    'pad5': [(2174.1, 1599.3), (2392.8, 1596.6), (2404.6, 1822.1), (2182.2, 1824.6)],
    'pad6': [(2444.4, 1595.0), (2664.6, 1593.5), (2680.6, 1818.8), (2456.7, 1820.5)],
    'pad7': [(2717.1, 1593.5), (2937.1, 1591.2), (2956.9, 1815.4), (2733.6, 1819.5)],
    'k7': [(3116.0, 772.5), (3186.3, 773.0), (3194.3, 840.8), (3123.4, 840.7)],
    'k8': [(3302.0, 772.9), (3372.9, 772.0), (3382.8, 841.1), (3310.9, 841.8)],
    'k9': [(3487.6, 770.5), (3559.4, 769.2), (3570.5, 837.7), (3497.4, 839.1)],
    'k4': [(3126.0, 902.1), (3199.1, 900.7), (3207.9, 970.0), (3135.0, 972.1)],
    'k5': [(3314.8, 899.2), (3386.6, 896.5), (3398.3, 966.4), (3325.4, 968.6)],
    'k6': [(3509.4, 896.5), (3583.3, 896.7), (3590.8, 967.9), (3518.3, 967.8)],
    'k1': [(3140.9, 1033.8), (3215.4, 1032.3), (3223.0, 1106.6), (3148.0, 1107.8)],
    'k2': [(3333.7, 1030.6), (3407.2, 1028.6), (3417.8, 1101.3), (3344.4, 1102.9)],
    'k3': [(3524.7, 1029.6), (3599.6, 1028.2), (3610.2, 1103.1), (3534.6, 1103.8)],
    'kdec': [(3153.9, 1166.6), (3229.9, 1165.4), (3238.2, 1241.0), (3161.8, 1242.0)],
    'k0': [(3348.3, 1162.8), (3423.4, 1161.5), (3433.6, 1237.4), (3357.9, 1238.6)],
    'kinc': [(3541.9, 1159.9), (3618.0, 1158.1), (3630.0, 1234.1), (3553.5, 1234.7)],
    'tempo': [(3171.6, 1344.2), (3248.9, 1342.9), (3257.8, 1421.6), (3179.7, 1422.8)],
    'timing': [(3368.0, 1341.6), (3445.0, 1339.1), (3456.1, 1417.0), (3378.8, 1419.1)],
    'tap': [(3567.4, 1339.5), (3644.8, 1338.4), (3656.3, 1417.0), (3578.5, 1418.1)],
    'start': [(3200.5, 1587.8), (3420.3, 1583.5), (3447.0, 1807.8), (3224.0, 1811.3)],
    'stop': [(3471.0, 1583.0), (3690.4, 1579.4), (3722.9, 1803.8), (3499.7, 1806.6)],
}
LEDS_PX = {'PATTERN': (732.3, 853.9), 'SONG': (726.3, 921.1), 'CHAIN': (719.1, 989.4), 'FUNCTION': (712.9, 1057.8), 'LEVEL': (705.3, 1162.6), 'SENS': (699.1, 1217.5), 'TUNE': (695.0, 1273.2), 'PAN': (690.1, 1328.9), 'INST1': (678.2, 1463.3), 'INST2': (674.6, 1521.1), 'INST3': (669.0, 1579.7), 'ERASE1': (644.1, 1892.1), 'ERASE2': (640.2, 1954.1), 'PLAYBACK': (3028.5, 1626.3), 'REC': (3034.1, 1703.2), 'SAVELOAD': (3041.2, 1781.8), 'TEMPO': (3124.6, 1319.6)}
LEDS_PX3 = {'PATTERN': (757.5, 1124.1), 'SONG': (746.0, 1218.9), 'CHAIN': (734.3, 1315.8), 'FUNCTION': (724.7, 1412.6), 'LEVEL': (709.6, 1562.3), 'SENS': (700.6, 1641.1), 'TUNE': (694.5, 1719.0), 'PAN': (686.5, 1797.7), 'INST1': (667.6, 1987.3), 'INST2': (660.3, 2069.6), 'INST3': (652.8, 2156.7), 'ERASE1': (615.1, 2585.8), 'ERASE2': (607.5, 2669.9), 'PLAYBACK': (3920.3, 2280.5), 'REC': (3928.0, 2386.5), 'SAVELOAD': (3934.2, 2494.5), 'TEMPO': (4065.5, 1863.3)}
PRINT = [  # text, box in the geometry photo (x0, y0, x1, y1), box in the legends photo
    ('GROUP', (562.0, 845.0, 668.0, 867.0), (503, 1106, 653, 1135)),
    ('SELECT', (559.0, 869.0, 684.0, 892.0), (498, 1142, 675, 1170)),
    ('PATTERN', (755.0, 840.0, 879.0, 860.0), (778, 1108, 955, 1133)),
    ('SONG', (746.0, 908.0, 822.0, 928.0), (767, 1203, 872, 1229)),
    ('CHAIN', (742.0, 977.0, 824.0, 997.0), (757, 1300, 874, 1326)),
    ('FUNCTION', (737.0, 1044.0, 875.0, 1065.0), (747, 1398, 946, 1425)),
    ('MULTI', (539.0, 1154.0, 636.0, 1177.0), (465, 1546, 601, 1575)),
    ('LEVEL', (728.0, 1151.0, 821.0, 1171.0), (732, 1547, 864, 1574)),
    ('SENS.', (723.0, 1206.0, 797.0, 1226.0), (724, 1625, 828, 1652)),
    ('TUNE', (719.0, 1261.0, 794.0, 1282.0), (717, 1704, 823, 1731)),
    ('PAN.', (713.0, 1319.0, 771.0, 1339.0), (708, 1784, 784, 1811)),
    ('INST.', (510.0, 1402.0, 589.0, 1425.0), (420, 1895, 530, 1926)),
    ('SELECT', (506.0, 1428.0, 638.0, 1452.0), (415, 1932, 599, 1964)),
    ('ERASE/', (479.0, 1797.0, 600.0, 1821.0), (368, 2448, 542, 2482)),
    ('NOTE', (477.0, 1825.0, 562.0, 1849.0), (364, 2488, 489, 2521)),
    ('CALL', (959.0, 837.0, 1033.0, 856.0), (1072, 1109, 1177, 1135)),
    ('PATTERN', (958.0, 857.0, 1084.0, 877.0), (1070, 1141, 1250, 1167)),
    ('REAL TIME', (1206.0, 831.0, 1357.0, 851.0), (1426, 1113, 1640, 1141)),
    ('REC.', (1205.0, 854.0, 1260.0, 876.0), (1423, 1145, 1502, 1171)),
    ('STEP REC.', (1452.0, 825.0, 1591.0, 847.0), (1775, 1116, 1971, 1145)),
    ('REFRAME', (1696.0, 823.0, 1828.0, 843.0), (2119, 1122, 2303, 1148)),
    ('SWING', (1943.0, 820.0, 2029.0, 839.0), (2464, 1126, 2583, 1153)),
    ('BAR PUNCH', (2202.0, 813.0, 2361.0, 834.0), (2822, 1130, 3041, 1157)),
    ('IN/OUT', (2203.0, 837.0, 2295.0, 859.0), (2824, 1161, 2951, 1187)),
    ('EXCHANGE', (2451.0, 808.0, 2601.0, 830.0), (3164, 1134, 3368, 1161)),
    ('COPY', (2721.0, 805.0, 2793.0, 823.0), (3531, 1137, 3632, 1162)),
    ('CALL', (952.0, 904.0, 1029.0, 923.0), (1064, 1204, 1170, 1231)),
    ('SONG', (954.0, 925.0, 1029.0, 946.0), (1062, 1236, 1169, 1263)),
    ('BUILD', (1202.0, 897.0, 1289.0, 919.0), (1419, 1209, 1542, 1235)),
    ('INSERT', (1452.0, 895.0, 1552.0, 914.0), (1773, 1212, 1913, 1239)),
    ('DELETE', (1696.0, 890.0, 1809.0, 910.0), (2116, 1217, 2272, 1244)),
    ('LEVEL', (1944.0, 886.0, 2036.0, 906.0), (2462, 1219, 2589, 1247)),
    ('CHANGE', (1944.0, 908.0, 2057.0, 928.0), (2461, 1251, 2617, 1278)),
    ('TEMPO', (2204.0, 880.0, 2301.0, 901.0), (2823, 1223, 2956, 1251)),
    ('CHANGE', (2204.0, 904.0, 2317.0, 924.0), (2821, 1255, 2976, 1282)),
    ('REPEAT/', (2456.0, 876.0, 2576.0, 896.0), (3168, 1226, 3332, 1254)),
    ('JUMP', (2458.0, 900.0, 2537.0, 920.0), (3170, 1260, 3279, 1285)),
    ('COPY', (2727.0, 871.0, 2801.0, 891.0), (3535, 1230, 3636, 1256)),
    ('CALL', (950.0, 972.0, 1024.0, 992.0), (1054, 1301, 1161, 1328)),
    ('CHAIN', (947.0, 995.0, 1031.0, 1015.0), (1051, 1334, 1172, 1360)),
    ('BUILD', (1199.0, 967.0, 1286.0, 987.0), (1413, 1305, 1536, 1331)),
    ('INSERT', (1449.0, 963.0, 1551.0, 984.0), (1767, 1308, 1910, 1336)),
    ('DELETE', (1695.0, 959.0, 1808.0, 979.0), (2113, 1311, 2269, 1338)),
    ('LEVEL', (1945.0, 952.0, 2038.0, 974.0), (2461, 1315, 2590, 1342)),
    ('CHANGE', (1945.0, 977.0, 2058.0, 997.0), (2461, 1347, 2617, 1374)),
    ('TEMPO', (2206.0, 949.0, 2303.0, 969.0), (2823, 1318, 2957, 1345)),
    ('CHANGE', (2206.0, 972.0, 2320.0, 992.0), (2822, 1350, 2978, 1377)),
    ('REPEAT/', (2458.0, 944.0, 2580.0, 965.0), (3171, 1321, 3334, 1349)),
    ('JUMP', (2461.0, 968.0, 2540.0, 987.0), (3171, 1354, 3280, 1380)),
    ('COPY', (2732.0, 940.0, 2806.0, 959.0), (3540, 1325, 3642, 1351)),
    ('OVER DUB', (944.0, 1039.0, 1088.0, 1060.0), (1046, 1398, 1251, 1425)),
    ('MIDI CH', (1196.0, 1036.0, 1302.0, 1055.0), (1406, 1402, 1557, 1428)),
    ('MIDI IN', (1447.0, 1032.0, 1547.0, 1051.0), (1762, 1404, 1902, 1431)),
    ('COMMANDS', (1445.0, 1053.0, 1603.0, 1075.0), (1758, 1437, 1980, 1465)),
    ('MIDI OUT', (1694.0, 1027.0, 1818.0, 1047.0), (2108, 1407, 2282, 1435)),
    ('COMMANDS', (1693.0, 1050.0, 1850.0, 1070.0), (2106, 1440, 2326, 1469)),
    ('MIDI', (1946.0, 1023.0, 2004.0, 1042.0), (2460, 1411, 2539, 1437)),
    ('DATA DUMP', (1946.0, 1045.0, 2105.0, 1066.0), (2459, 1443, 2679, 1471)),
    ('SYNC', (2208.0, 1017.0, 2281.0, 1039.0), (2823, 1413, 2923, 1441)),
    ('ASSIGN', (2464.0, 1012.0, 2563.0, 1034.0), (3174, 1417, 3308, 1445)),
    ('SAVE/', (2738.0, 1009.0, 2818.0, 1029.0), (3545, 1420, 3655, 1447)),
    ('LOAD', (2739.0, 1033.0, 2813.0, 1053.0), (3546, 1453, 3646, 1479)),
    ('B D 1', (918.0, 1448.0, 991.0, 1469.0), (997, 1974, 1100, 2001)),
    ('S D 1', (1184.0, 1443.0, 1255.0, 1465.0), (1376, 1964, 1477, 2005)),
    ('TOM HI', (1436.0, 1437.0, 1535.0, 1458.0), (1733, 1973, 1873, 2000)),
    ('TOM MID', (1689.0, 1431.0, 1813.0, 1453.0), (2088, 1972, 2259, 2000)),
    ('TOM LO', (1944.0, 1427.0, 2053.0, 1448.0), (2444, 1973, 2592, 2002)),
    ('HH CLOSE', (2202.0, 1423.0, 2349.0, 1444.0), (2799, 1976, 3000, 2004)),
    ('RIDE 1', (2489.0, 1421.0, 2581.0, 1443.0), (3192, 1977, 3315, 2006)),
    ('CRASH 1', (2748.0, 1416.0, 2872.0, 1439.0), (3542, 1982, 3708, 2011)),
    ('B D 2', (914.0, 1506.0, 994.0, 1528.0), (990, 2055, 1102, 2084)),
    ('S D 2', (1181.0, 1501.0, 1259.0, 1523.0), (1369, 2055, 1481, 2083)),
    ('COWBELL', (1432.0, 1495.0, 1573.0, 1517.0), (1727, 2053, 1923, 2081)),
    ('CLAPS', (1689.0, 1489.0, 1785.0, 1511.0), (2085, 2053, 2217, 2080)),
    ('SHAKER', (1945.0, 1485.0, 2060.0, 1507.0), (2441, 2053, 2599, 2082)),
    ('HH OPEN', (2204.0, 1481.0, 2334.0, 1503.0), (2800, 2055, 2976, 2084)),
    ('RIDE 2', (2493.0, 1479.0, 2592.0, 1500.0), (3194, 2059, 3328, 2088)),
    ('CRASH 2', (2754.0, 1476.0, 2882.0, 1498.0), (3547, 2062, 3729, 2102)),
    ('B D 3', (911.0, 1565.0, 991.0, 1586.0), (983, 2138, 1096, 2167)),
    ('S D 3', (1179.0, 1560.0, 1257.0, 1581.0), (1365, 2137, 1476, 2165)),
    ('AGOGO', (1431.0, 1553.0, 1530.0, 1575.0), (1723, 2134, 1861, 2163)),
    ('CONGA', (1688.0, 1548.0, 1787.0, 1570.0), (2083, 2132, 2218, 2162)),
    ('TAMBOURINE', (1943.0, 1543.0, 2123.0, 1565.0), (2438, 2134, 2684, 2163)),
    ('TIMBALE', (2205.0, 1540.0, 2335.0, 1561.0), (2799, 2135, 2974, 2166)),
    ('CLAVES', (2495.0, 1537.0, 2608.0, 1559.0), (3194, 2139, 3384, 2168)),
    ('CHINA', (2760.0, 1535.0, 2850.0, 1557.0), (3553, 2142, 3675, 2171)),
    ('PLAY', (3050.0, 1601.0, 3124.0, 1622.0), (3946, 2238, 4051, 2270)),
    ('BACK', (3052.0, 1627.0, 3131.0, 1648.0), (3951, 2277, 4060, 2306)),
    ('REC.', (3059.0, 1691.0, 3119.0, 1713.0), (3943, 2367, 4040, 2396)),
    ('SAVE/', (3066.0, 1756.0, 3150.0, 1778.0), (3964, 2455, 4081, 2485)),
    ('LOAD', (3068.0, 1782.0, 3145.0, 1805.0), (3967, 2492, 4073, 2522)),
    ('START', (3275.0, 1846.0, 3387.0, 1871.0), (4248, 2586, 4399, 2619)),
    ('STOP/', (3497.0, 1842.0, 3603.0, 1867.0), (4545, 2583, 4684, 2617)),
    ('CONT. START', (3500.0, 1869.0, 3724.0, 1897.0), (4546, 2619, 4841, 2656)),
    ('TEMPO', (3146.0, 1304.0, 3263.0, 1328.0), (4092, 1839, 4254, 1870)),
    ('TIMING', (3342.0, 1275.0, 3456.0, 1298.0), (4364, 1804, 4521, 1835)),
    ('ADJUST', (3346.0, 1302.0, 3472.0, 1325.0), (4371, 1841, 4543, 1873)),
    ('TAP', (3569.0, 1299.0, 3631.0, 1321.0), (4670, 1843, 4755, 1873)),
    ('BACK/', (3366.0, 1438.0, 3470.0, 1461.0), (4391, 2029, 4532, 2060)),
    ('FLAM', (3370.0, 1465.0, 3466.0, 1489.0), (4395, 2066, 4526, 2097)),
    ('ENTER/', (3559.0, 1434.0, 3682.0, 1458.0), (4650, 2030, 4814, 2060)),
    ('REPEAT', (3562.0, 1461.0, 3693.0, 1485.0), (4653, 2066, 4827, 2097)),
    ('7', (3135.0, 739.0, 3150.0, 757.0), (4102, 1055, 4127, 1082)),
    ('8', (3321.0, 737.0, 3339.0, 754.0), (4362, 1057, 4389, 1084)),
    ('9', (3512.0, 736.0, 3526.0, 752.0), (4620, 1061, 4647, 1088)),
    ('4', (3146.0, 866.0, 3165.0, 885.0), (4111, 1233, 4139, 1260)),
    ('5', (3336.0, 864.0, 3355.0, 883.0), (4378, 1234, 4404, 1262)),
    ('6', (3530.0, 860.0, 3545.0, 880.0), (4638, 1237, 4665, 1265)),
    ('1', (3165.0, 997.0, 3175.0, 1016.0), (4131, 1414, 4146, 1441)),
    ('2', (3353.0, 994.0, 3373.0, 1014.0), (4395, 1415, 4420, 1443)),
    ('3', (3548.0, 992.0, 3564.0, 1011.0), (4657, 1417, 4684, 1445)),
    ('<', (3175.0, 1130.0, 3199.0, 1148.0), (4139, 1597, 4170, 1624)),
    ('0', (3370.0, 1126.0, 3389.0, 1147.0), (4410, 1598, 4438, 1627)),
    ('>', (3565.0, 1124.0, 3585.0, 1143.0), (4673, 1600, 4703, 1628)),
    ('METRONOME', None, (3270, 724, 3534, 751)),  # T1's line takes in part of the line under it: from T3 (x1: the last letter, not the knob's tick)
    ('VOLUME', (2514.0, 535.0, 2642.0, 556.0), (3270, 762, 3445, 789)),
    ('STEREO', None, (4050, 734, 4214, 760)),
    ('VOLUME', None, (4051, 766, 4227, 793))  # x1: the last letter (threshold 110), not the knob's ring,
]
NOTE_LINE = [(960.0, 1904.0), (1000.0, 1904.0), (1040.0, 1903.5), (1080.0, 1903.5), (1120.0, 1903.0), (1160.0, 1903.0), (1240.0, 1902.5), (1280.0, 1902.0), (1320.0, 1902.0), (1360.0, 1900.5), (1400.0, 1900.0), (1440.0, 1899.5), (1520.0, 1898.0), (1560.0, 1896.5), (1600.0, 1896.0), (1640.0, 1895.5), (1680.0, 1894.0), (1720.0, 1894.0), (1760.0, 1893.0), (1800.0, 1891.5), (1840.0, 1891.5), (1880.0, 1891.0), (1920.0, 1890.0), (1960.0, 1889.0), (2000.0, 1888.5), (2040.0, 1888.0), (2080.0, 1887.5), (2120.0, 1887.5), (2160.0, 1886.5), (2200.0, 1886.5), (2240.0, 1886.0), (2320.0, 1885.0), (2360.0, 1885.5), (2400.0, 1885.0), (2440.0, 1884.0), (2480.0, 1884.0), (2520.0, 1884.0), (2600.0, 1882.0), (2640.0, 1882.5), (2680.0, 1882.0), (2720.0, 1882.0), (2880.0, 1879.0), (2920.0, 1878.0)]
NOTE_LINE_ENDS_X = (833, 2932)
NOTES_PX = {'0_lower': (911, 1921, 939, 1984), '0_upper': (920, 1865, 934, 1894), '1_lower': (1186, 1918, 1212, 1979), '1_upper': (1194, 1864, 1206, 1890), '2_lower': (1457, 1914, 1484, 1977), '2_upper': (1462, 1855, 1483, 1886), '3_lower': (1731, 1908, 1759, 1960), '3_upper': (1735, 1856, 1753, 1873), '4_lower': (2004, 1903, 2032, 1967), '4_upper': (2007, 1844, 2026, 1876), '5_lower': (2278, 1900, 2305, 1959), '5_upper': (2278, 1846, 2298, 1869), '6_lower': (2553, 1898, 2580, 1961), '6_upper': (2554, 1839, 2573, 1870), '7_lower': (2830, 1895, 2856, 1954), '7_upper': (2826, 1838, 2848, 1864)}
STRIP_DIGITS_PX = [(956, 1373, 963, 1392), (1215, 1367, 1232, 1386), (1478, 1361, 1495, 1380), (1737, 1355, 1756, 1375), (2000, 1351, 2017, 1371), (2260, 1348, 2278, 1367), (2524, 1344, 2539, 1363), (2790, 1342, 2808, 1361)]
RULES_PX = [
    (909, 820.2, 2200, 799.2, 2.0),
    (723, 824.8, 894, 821.7, 2.0),
    (903, 887.4, 2144, 867.6, 2.0),
    (719, 891.6, 889, 888.9, 3.0),
    (899, 955.3, 2196, 933.6, 2.0),
    (709, 960.1, 882, 957.1, 2.0),
    (891, 1023.5, 2182, 1001.8, 2.0),
    (704, 1028.5, 877, 1025.1, 3.0),
    (887, 1093.4, 2372, 1068.0, 3.0),
    (699, 1097.6, 873, 1095.3, 3.0),
    (697, 1130.6, 869, 1128.3, 3.0),
    (692, 1183.7, 866, 1180.7, 3.0),
    (687, 1238.6, 861, 1236.4, 3.0),
    (3123, 1263.1, 3662, 1255.8, 2.0),
    (682, 1295.5, 858, 1292.7, 3.0),
    (676, 1351.5, 853, 1348.8, 3.0),
    (861, 1426.1, 2899, 1393.6, 3.0),
    (859, 1481.6, 2903, 1449.1, 3.0),
    (3146, 1507.9, 3698, 1499.7, 3.0),
    (855, 1540.2, 2911, 1507.8, 3.0),
    (850, 1596.9, 2914, 1565.2, 3.0)]

# ---- T1: the bend (slope -> rear section), its tone step: strongest rising edge down each column,
# x 1750-3550 (left of 1750 the step is lost in the slot's shadow and the logo)
BEND = [(1750, 320.7), (1850, 319.0), (1950, 323.6), (2050, 313.5), (2150, 316.5), (2250, 311.0), (2350, 312.9),
        (2450, 310.8), (2550, 303.4), (2650, 302.8), (2750, 303.3), (2850, 300.8), (2950, 301.1), (3050, 300.9),
        (3150, 297.2), (3250, 297.5), (3350, 294.9), (3450, 293.0), (3550, 293.9)]
# ---- T1: the case's rear edge (top of the rear face), rising edge from the background; x 600-2400
# (1800 dropped: a scratch; right of 2400 the background is as dark as the case)
REAR_EDGE = [(600, 79.9), (800, 75.3), (1000, 70.4), (1200, 65.6), (1400, 60.3), (1600, 56.6), (2000, 46.0),
             (2200, 37.4), (2400, 32.8)]

# ---- T3: the LCD (lit, row 1 reads "CALL   PTN 10."). Dot-column strokes found on the glyphs:
# (character column, dot column within the 5-dot cell, x px). Fitted: x = x0 + pitch*col + dot*pitch/5.92
LCD_STROKES = [(0, 0, 2268), (1, 0, 2304), (1, 4, 2330), (2, 0, 2342), (3, 0, 2379), (7, 0, 2527), (8, 2, 2576),
               (9, 0, 2601), (9, 4, 2627), (11, 2, 2688), (12, 0, 2712), (12, 4, 2737)]
LCD_DOT_RATIO = 0.60 / 3.55  # standard dot pitch / character pitch
# T3 opening edges, strongest gradient across each side at two heights: left x, right x
LCD_T3_LEFT = (2239.6, 2236.9)   # at y 700 and 820
LCD_T3_RIGHT = (2876.9, 2877.0)
# T1 opening: left/right edges (rms 0.07 px), top edge = the opening's rear edge (outer edge of its
# visible rear wall), the wall's lower edge (where the glass starts), bottom edge
LCD_T1_LEFT = [(1765.2, 520), (1765.4, 550), (1765.3, 580)]
LCD_T1_RIGHT = [(2229.1, 520), (2230.0, 550), (2231.2, 580)]
LCD_T1_TOP = [(1850, 507.7), (2000, 505.9), (2150, 502.9)]
LCD_T1_WALL = [(2000, 525.6), (2150, 523.2)]
LCD_T1_BOTTOM = [(1850, 606.6), (2000, 604.2), (2150, 601.3)]

# ---- T1: the smoked window (the plate over the LCD and the knobs): edges, strongest gradient
WIN_LEFT = [(1478.7, 460), (1477.8, 500), (1476.7, 540), (1475.7, 580), (1474.5, 620)]
WIN_RIGHT = [(3511.4, 440), (3517.7, 480), (3523.9, 520), (3529.9, 560), (3536.0, 600)]
WIN_TOP = [(1600, 426.2), (1900, 421.0), (2300, 412.0), (2700, 403.2), (3000, 398.6), (3300, 396.2)]
WIN_BOTTOM = [(1600, 671.6), (1900, 666.3), (2300, 658.1), (2700, 649.8), (3000, 645.6), (3300, 642.7)]
# ---- T1: the cartridge slot (dark recess, upper left)
SLOT_TOP = [(680, 448.4), (800, 445.3), (920, 441.2), (1020, 438.4)]
SLOT_BOTTOM = [(680, 573.2), (800, 569.7), (920, 566.1), (1020, 563.1)]
SLOT_LEFT = [(631.9, 470), (628.6, 500), (625.5, 530), (623.3, 550)]
SLOT_RIGHT = [(1061.1, 470), (1059.2, 500), (1057.2, 530), (1055.4, 550)]

# ---- T1: the logos on the rear section (bright print, threshold 45 over the section's median, split
# at the emptiest row between the wordmark and the line under it)
LOGO_KAWAI = (650, 228, 970, 292)
LOGO_TAGLINE = (646, 294, 964, 313)      # "DIGITAL DRUM MACHINE", under the KAWAI wordmark
LOGO_R100 = (1007, 215, 1581, 303)

# ---- knobs. T3: white ticks and the pointer (threshold 110, components, principal axis): ends px
KNOB_T3 = {
    'metronome': {'ticks': [((3650.0, 630.9), (3650.6, 647.0)), ((3609.4, 838.2), (3589.8, 872.4)), ((3709.3, 842.8), (3729.1, 872.9))],
                  'pointer': ((3659.2, 748.5), (3603.7, 827.8)), 'pointer_px': 579, 'ring_r': 109.6},
    'volume': {'ticks': [((4334.6, 635.8), (4337.1, 658.2)), ((4300.7, 847.4), (4285.6, 874.8)), ((4407.5, 852.4), (4424.4, 876.7))],
               'pointer': ((4366.2, 757.2), (4305.9, 836.7)), 'pointer_px': 569, 'ring_r': 110.4},
}
# ring_r: the recess ring's outer edge, circle fit to 69 radial edges (rms 5-6 px)
# T1: the METRONOME knob's cap (bright in T1), circle fit to 71 radial edges: centre, radius (rms 2.6 px)
KNOB_CAP_T1 = (2815.6, 500.4, 58.3)

# ---- T1: LED bezels, circle fits to 36 radial edges (outer radius px; rms 0.3-0.4 px)
LED_R_T1 = {'REC': 9.63, 'SAVELOAD': 9.47, 'TEMPO': 8.88, 'SONG': 8.80}

# ---- the side photo (SI), px, x toward the front: the profile's points (strongest edges along rows
# and columns; the camera's roll 0.21 deg, from the tray's bottom, is below a pixel over these spans)
SIDE = {
    'rear_bottom_x': 209.0,  # the rear face's foot: the rear-most point
    'rear_top_x': 263.0,     # the rear face's top edge (the case's rear edge seen from above)
    'rear_face_top_y': 1640.0, 'rear_face_bottom_y': 2000.0,
    'bend_x': 675.0,         # the rear section meets the slope (660-690)
    'slope': ((700, 1586.8), (2700, 1869.0)),  # the slope's top line
    'crease_x': 2795.0,      # the slope meets the curved front bevel (2790-2800)
    'front_x': 2888.0,       # the lip's front face, the front-most point
    'top_y': 1586.8, 'shell_bottom_y': 2025.0, 'tray_bottom_y': 2208.0,
}

# ---- colours: median RGB of each face, per photo (T1 and T3; medians over the samples listed, glare
# (any channel >= 248) and off-face samples dropped). The two photos are exposed very differently;
# the value drawn is their mean.
COLOURS = {
    'panel': ((123, 124, 126), (94, 99, 106)),          # 5 patches between the controls, each photo
    'key': ((154, 151, 137), (72, 74, 61)),             # the 19 small keys' top faces (inner 30 %)
    'rocker': ((157, 154, 132), (99, 102, 92)),         # the 8 rockers (inner 25 %)
    'pad': ((196, 191, 162), (156, 159, 148)),          # the 8 pads (inner 30 %)
    'start': ((243, 142, 80), (205, 91, 29)),
    'stop': ((101, 139, 233), (43, 93, 123)),
    'strip': ((251, 160, 91), (232, 145, 99)),          # between the strip's digits (T1 R just under clip)
    'strip_ink': ((161, 89, 52), (114, 71, 56)),        # the strip's digits: darkest 15 % (thin strokes, blended)
    'legend': ((255, 254, 248), (227, 233, 238)),       # brightest 7 % in large print lines (T1 clips)
    'print_orange': ((248, 170, 114), (193, 120, 91)),  # note symbols and their rule: reddest 5 % (T1, 3 symbols), 2 % (T3 band)
    'window': ((43, 39, 36), (10, 13, 11)),             # the smoked plate away from the LCD and knobs
    'lcd_off': ((163, 156, 116), None),                 # T1 (unlit)
    'lcd_lit': (None, (86, 98, 70)),                    # T3 lit: background (brightest 40 %)
    'lcd_ink': (None, (31, 42, 29)),                    # T3 lit: the characters (darkest 8 %)
    'slot': ((88, 83, 80), (11, 15, 11)),
    'lip': ((5, 5, 4), None),                           # the black front bevel and lip, T1 (T3 crops it)
    'knob': (None, (8, 12, 11)),                        # T3 knob bodies; T1's caps catch the sky (196, 200, 203)
    'knob_mark': (None, (227, 233, 238)),               # T3 ticks and pointer: the legend white
    'led_off_red': ((54, 23, 26), (16, 11, 8)),         # unlit red LEDs, disc r 4-5 px: median of T1 LEVEL..ERASE2 (8), T3 SONG..ERASE2 (11)
    'led_off_green': ((62, 81, 58), (36, 65, 43)),      # PLAY BACK's LED is green in both photos
    'led_on_red': (None, (248, 17, 97)),                # T3 lit PATTERN (252, 5, 92) and INST 1 (245, 29, 102), mean
}

# ---- the rear (RE, straight on at panel height; seen from behind, POWER at the left)
# jack holes: circle fits to the dark hole's edge, 48 radial edges (centre x, y, radius px)
REAR_JACKS = {
    'TAPE/CLK IN': (1825.5, 1593.3, 23.6), 'TAPE OUT': (1945.2, 1592.2, 24.5), 'CLK OUT': (2068.6, 1592.1, 21.6),
    'HH': (2190.4, 1591.9, 24.5), 'START/STOP': (2316.3, 1593.7, 24.0), 'TRIG.OUT': (2442.6, 1593.9, 24.8),
    'METRO.': (2569.6, 1595.4, 24.5),
    'PHONES': (1159.0, 1713.0, 24.4), 'R': (1301.4, 1711.4, 23.9), 'L(MONO)': (1412.1, 1710.6, 21.2),
    '8': (1704.1, 1711.6, 22.6), '7': (1826.4, 1715.5, 24.1), '6': (1946.3, 1717.5, 24.3), '5': (2072.5, 1711.8, 20.5),
    '4': (2194.0, 1714.5, 23.1), '3': (2318.3, 1717.6, 24.3), '2': (2445.3, 1719.1, 23.9), '1': (2572.7, 1718.5, 24.0),
}
# jacks whose fit is poor (rms > 2.5 px: the mains cord crosses L(MONO) and 8; 5 a reflection): their
# x, y come from the row's line and the column spacing below instead
REAR_JACKS_POOR = ('L(MONO)', '8', '5', 'CLK OUT')
# 5-pin DINs: circle fits to the shell's outer edge (rms 5-6 px: the shells are dull)
REAR_DINS = {'THRU': (1022.1, 1571.2, 42.4), 'OUT': (1161.9, 1568.1, 39.7), 'IN': (1301.1, 1570.8, 40.1),
             'SYNC IN/OUT': (1499.0, 1574.4, 42.3)}
REAR_SCREWS = [(934.5, 1568.5, 20.2), (1392.5, 1569.5, 22.3)]  # Hough circles on the two screw heads
REAR_POWER = (255, 1514, 388, 1615)  # the rocker's dark housing: strongest edges across it
# the outline: the shell's ends (strongest edge along rows), its top edge, its bottom (columns)
REAR_END_L = [(90, 1550), (86, 1600), (81, 1650), (68, 1790)]
REAR_END_R = [(2919, 1550), (2923, 1600), (2926, 1650), (2930, 1700), (2933, 1750), (2937, 1790)]
REAR_TOP = [(400, 1459), (2300, 1464), (2650, 1465)]
REAR_SHELL_BOTTOM = [(400, 1781), (800, 1785)]
REAR_TRAY = {'left_x': 168, 'left_y': 1840, 'bottom_y': 1926}  # the bottom tray under the shell (inset)
REAR_CORNER = {'end_x_at_1500': 100}  # the left end at y 1500, 35 px under the top: the rounded corner
# the CAUTION box's ruled frame: peaks of the white line across it
NOTICE_TOP = [(300, 1676.5), (600, 1679.7), (900, 1681.5)]
NOTICE_BOTTOM = [(300, 1777.7), (600, 1781.2), (900, 1784.1)]
NOTICE_LEFT = [(138.2, 1700), (136.0, 1740), (134.9, 1765)]
NOTICE_RIGHT = [(1020.2, 1700), (1019.0, 1740), (1018.3, 1765)]
# print on the rear: bright components grouped along lines (threshold 55 over the local median)
REAR_LABELS = [
    ('ON', (215, 1557, 255, 1578)), ('OFF', (409, 1564, 449, 1579)), ('POWER', (284, 1635, 358, 1651)),
    ('MIDI', (875, 1639, 921, 1655)), ('THRU', (993, 1640, 1052, 1656)), ('OUT', (1139, 1640, 1183, 1656)),
    ('IN', (1293, 1642, 1313, 1657)), ('SYNC IN/OUT', None),
    ('TAPE/CLK IN', (1735, 1653, 1877, 1670)), ('TAPE OUT', (1893, 1654, 2006, 1671)), ('CLK OUT', (2025, 1654, 2127, 1671)),
    ('HH', (2177, 1654, 2210, 1671)), ('START/STOP', (2237, 1655, 2388, 1672)), ('TRIG.OUT', (2405, 1656, 2518, 1673)),
    ('METRO.', (2538, 1656, 2626, 1673)),
    ('PHONES', (1113, 1773, 1203, 1790)), ('R', (1292, 1774, 1306, 1790)), ('L(MONO)', None),
    ('OUTPUTS', (1522, 1777, 1628, 1794)),
    ('8', (1701, 1778, 1716, 1795)), ('7', (1820, 1779, 1834, 1795)), ('6', (1941, 1780, 1956, 1797)),
    ('5', (2065, 1782, 2080, 1798)), ('4', (2187, 1783, 2203, 1799)), ('3', (2314, 1784, 2330, 1800)),
    ('2', (2441, 1786, 2456, 1800)), ('1', (2573, 1786, 2578, 1800)),
]
# the two labels the mains cord crosses in RE, from r100-rear-afz2576135.jpg (sharp, uncovered), mapped
# into RE by a scale and offset fitted on five jack centres measured in both (circle fits, as above)
REAR2_LABELS = {'SYNC IN/OUT': (2456, 972, 2725, 1001), 'L(MONO)': (2354, 1219, 2514, 1250)}
REAR2_PAIRS = [((1949.4, 1112.1), (1159.0, 1713.0)), ((2220.3, 1113.0), (1301.4, 1711.4)),
               ((2436.5, 1115.4), (1412.1, 1710.6)), ((2974.4, 1118.0), (1704.1, 1711.6)),
               ((3206.2, 886.6), (1825.5, 1593.3))]
# the CAUTION box's lines (the lead words are larger: their own boxes)
NOTICE_LINES = [
    ('CAUTION: TO REDUCE THE RISK OF', (154, 1686, 428, 1709), ('CAUTION:', (154, 1686, 247, 1707))),
    ('ELECTRIC SHOCK, DO NOT REMOVE COVER.', (153, 1713, 442, 1730), None),
    ('NO USER-SERVICEABLE PARTS INSIDE. REFER', (152, 1733, 461, 1749), None),
    ('SERVICING TO QUALIFIED SERVICE PERSONNEL.', (151, 1752, 474, 1773), None),
    ('AVIS: RISQUE DE CHOC ELECTRIQUE-NE PAS OUVRIR.', (488, 1690, 1005, 1714), ('AVIS: RISQUE DE CHOC ELECTRIQUE', (488, 1690, 887, 1713))),
    ('WARNING: TO REDUCE THE RISK OF FIRE OR ELECTRIC SHOCK', (488, 1728, 960, 1754), ('WARNING:', (488, 1728, 584, 1750))),
    ('DO NOT EXPOSE THIS PRODUCT TO RAIN OR EXTREME MOISTURE.', (487, 1752, 939, 1773), None),
]
# the printed dashes between the labels (thin bright runs >= 20 px, opened with a 15 px bar): x0, x1, y
REAR_DASHES = [(928, 986, 1647), (1058, 1132, 1648), (1188, 1288, 1648.5),   # MIDI —— THRU —— OUT —— IN
               (1081, 1103, 1781.5),                                          # — PHONES
               (1470, 1514, 1785), (1636, 1686, 1786.5),                      # L(MONO) —— OUTPUTS —— 8
               (2598, 2622, 1796)]                                            # 1 —

# ---- T1: the orange strip's ends: the extreme columns of the closed orange mask, rows 1340-1395
STRIP_ENDS_X = (866, 2892)
# ---- T3: right ends of the rules that run into T1's glare (end points of the T3 rule fits)
RULE_ENDS_T3 = {'grid': [(3711, 1125.2), (3715, 1219.0), (3719, 1312.0), (3724, 1407.1), (3728, 1502.4)],
                'pads': [(3753, 1964.6), (3756, 2041.1), (3760, 2121.6), (3766, 2199.8)]}
RULE_T3_PX = 3.0  # px, the rules' median thickness in T3 (the sharper photo)
# the rear section's colour, T1 (3 patches, median) and T3 (3 patches along the logo's rows, median)
COLOURS['rear_section'] = ((109, 104, 101), (18, 19, 15))
# ---- side photo: the rear section's top line (rising 8 px over 300 toward the bend)
SIDE['rear_section'] = ((300, 1589.0), (600, 1581.0))

# heights of raised parts' top faces above the slope (mm), from the bands of their side walls seen in
# T1 (pads 3-5 mm, mean 4.2; the small keys 1.3-1.5). The rockers and START/STOP were not measured:
# taken as the small keys and as the pads. LEDs: 1 mm (their domes; not measured).
HEIGHT = {'pad': 4.2, 'key': 1.4, 'rocker': 1.4, 'start': 4.2, 'led': 1.0}

KEY_IDS = {  # machines/r100/core/board.h, enum Key
    'k0': 32, 'k1': 33, 'k2': 34, 'k3': 35, 'k4': 36, 'k5': 37, 'k6': 38, 'k7': 39, 'k8': 40, 'k9': 41,
    'kdec': 42, 'kinc': 43, 'tempo': 44, 'timing': 45, 'tap': 46, 'start': 48, 'stop': 49,
    'group': 50, 'multi': 51, 'inst': 52, 'erase': 53}
KEY_NAMES = {  # as the panel prints them (beside or above the key)
    'k0': '0', 'k1': '1', 'k2': '2', 'k3': '3', 'k4': '4', 'k5': '5', 'k6': '6', 'k7': '7', 'k8': '8', 'k9': '9',
    'kdec': '<', 'kinc': '>', 'tempo': 'TEMPO', 'timing': 'TIMING ADJUST', 'tap': 'TAP', 'start': 'START',
    'stop': 'STOP/CONT. START', 'group': 'GROUP SELECT', 'multi': 'MULTI', 'inst': 'INST. SELECT', 'erase': 'ERASE/NOTE'}
LED_NAMES = {  # as printed beside each LED
    'PATTERN': 'PATTERN', 'SONG': 'SONG', 'CHAIN': 'CHAIN', 'FUNCTION': 'FUNCTION',
    'LEVEL': 'LEVEL', 'SENS': 'SENS.', 'TUNE': 'TUNE', 'PAN': 'PAN.',
    'INST1': 'INST. SELECT 1', 'INST2': 'INST. SELECT 2', 'INST3': 'INST. SELECT 3',
    'ERASE1': 'ERASE/NOTE 1', 'ERASE2': 'ERASE/NOTE 2',
    'PLAYBACK': 'PLAY BACK', 'REC': 'REC.', 'SAVELOAD': 'SAVE/LOAD', 'TEMPO': 'TEMPO'}
NOTE_SYMBOLS = ['quarter note', 'quarter rest', 'eighth note', 'eighth rest', 'sixteenth note', 'sixteenth rest',
                'thirty-second note', 'thirty-second rest']  # read on T1/T3 at full size, pads 1-8

# Helvetica Bold (the standard Adobe metrics, 1000 units/em): advance widths and ink extents (left,
# right) of the characters the panel prints; cap height 720
HELV_ADV = {' ': 278, '.': 278, '/': 278, '<': 584, '>': 584, 'A': 722, 'B': 722, 'C': 722, 'D': 722, 'E': 667,
            'F': 611, 'G': 778, 'H': 722, 'I': 278, 'J': 556, 'K': 722, 'L': 611, 'M': 833, 'N': 722, 'O': 778,
            'P': 667, 'R': 722, 'S': 667, 'T': 611, 'U': 722, 'V': 667, 'W': 944, 'X': 667, 'Y': 667,
            **{d: 556 for d in '0123456789'}}
HELV_INK = {'.': (62, 210), '/': (-55, 340), '0': (31, 520), '1': (69, 378), '2': (31, 516), '3': (26, 516),
            '4': (26, 523), '5': (26, 516), '6': (31, 521), '7': (25, 527), '8': (26, 518), '9': (30, 522),
            '<': (11, 586), '>': (11, 586), 'A': (26, 707), 'B': (79, 672), 'C': (45, 685), 'D': (76, 685),
            'E': (81, 626), 'F': (76, 586), 'G': (42, 710), 'H': (75, 655), 'I': (64, 214), 'J': (22, 483),
            'K': (79, 714), 'L': (76, 583), 'M': (74, 770), 'N': (74, 658), 'O': (49, 739), 'P': (80, 630),
            'R': (80, 680), 'S': (42, 632), 'T': (16, 599), 'U': (76, 655), 'V': (23, 654), 'W': (15, 929),
            'X': (16, 654), 'Y': (17, 657)}


# ------------------------------------------------------------------------------------------ helpers
def line_h(pts):
    pts = np.array(pts, float)
    c = pts.mean(0)
    _, _, vt = np.linalg.svd(pts - c)
    n = vt[1]
    return np.array([n[0], n[1], -n @ c])


def line_rms(pts):
    l = line_h(pts)
    return float(np.sqrt(np.mean([(l[0] * x + l[1] * y + l[2]) ** 2 for x, y in pts])))


def meet(a, b):
    p = np.cross(a, b)
    return p[:2] / p[2]


def homog(src, dst):
    a = []
    for (x, y), (u, v) in zip(src, dst):
        a.append([x, y, 1, 0, 0, 0, -u * x, -u * y, -u])
        a.append([0, 0, 0, x, y, 1, -v * x, -v * y, -v])
    _, _, vt = np.linalg.svd(np.array(a, float))
    h = vt[-1].reshape(3, 3)
    return h / h[2, 2]


def apply(h, p):
    q = h @ np.array([p[0], p[1], 1.0])
    return np.array([q[0] / q[2], q[1] / q[2]])


def corners_of(b):
    x0, y0, x1, y1 = b
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


class Camera:
    """T1's camera from the rectangle TL, TR, BR, BL (image px) = (0,0), (W,0), (W,D), (0,D) on the
    slope's plane; D from the rectangle's equal scale on both axes at the assumed f."""

    def __init__(self, corners, f, pp, W):
        c = [np.subtract(p, pp) for p in corners]
        h0 = homog([(0, 0), (1, 0), (1, 1), (0, 1)], c)
        g1, g2 = h0[:, 0], h0[:, 1]
        n1 = np.sqrt((g1[0] ** 2 + g1[1] ** 2) / f ** 2 + g1[2] ** 2)
        n2 = np.sqrt((g2[0] ** 2 + g2[1] ** 2) / f ** 2 + g2[2] ** 2)
        self.aspect = n2 / n1
        f2 = -(g1[0] * g2[0] + g1[1] * g2[1]) / (g1[2] * g2[2])
        self.f_orth = math.sqrt(f2) if f2 > 0 else float('nan')  # f the right angle alone implies
        self.W, self.D = W, self.aspect * W
        h = homog([(0, 0), (W, 0), (W, self.D), (0, self.D)], c)
        m = np.linalg.inv(np.diag([f, f, 1.0])) @ h
        lam = 1 / np.linalg.norm(m[:, 0])
        r1, r2, t = m[:, 0] * lam, m[:, 1] * lam, m[:, 2] * lam
        if t[2] < 0:
            r1, r2, t = -r1, -r2, -t
        u, _, vt = np.linalg.svd(np.column_stack([r1, r2, np.cross(r1, r2)]))
        self.R, self.t, self.f, self.pp = u @ vt, t, f, pp
        self.C = -self.R.T @ t
        self.up = 1.0 if self.C[2] > 0 else -1.0  # z of a point h mm above the plane is up * h

    def ray(self, px):
        d = self.R.T @ np.array([(px[0] - self.pp[0]) / self.f, (px[1] - self.pp[1]) / self.f, 1.0])
        return self.C, d

    def plane(self, px, h=0.0):
        """(u, v) where the ray through px meets the plane h mm above the slope"""
        c, d = self.ray(px)
        s = (self.up * h - c[2]) / d[2]
        x = c + s * d
        return np.array([x[0], x[1]])

    def meet_plane(self, px, n, x0):
        c, d = self.ray(px)
        s = n @ (x0 - c) / (n @ d)
        return c + s * d

    def project(self, x):
        y = self.R @ np.asarray(x, float) + self.t
        return np.array([self.f * y[0] / y[2] + self.pp[0], self.f * y[1] / y[2] + self.pp[1]])


def r1(v):
    return round(float(v), 1)


def r2(v):
    return round(float(v), 2)


def rgb(pair):
    vals = [np.array(v, float) for v in pair if v is not None]
    m = np.mean(vals, 0)
    return '#%02x%02x%02x' % tuple(int(round(c)) for c in m)


def ink_width_units(text):
    w = sum(HELV_ADV[c] for c in text)
    first, last = text[0], text[-1]
    return w - HELV_INK[first][0] - (HELV_ADV[last] - HELV_INK[last][1])


# ------------------------------------------------------------------------------------------ main
def main():
    # 1. T1's camera
    lines = {'left': line_h(CASE_L), 'right': line_h(CASE_R), 'strip_top': line_h(STRIP_TOP), 'crease': line_h(CREASE)}
    rms = {'left': line_rms(CASE_L), 'right': line_rms(CASE_R), 'strip_top': line_rms(STRIP_TOP), 'crease': line_rms(CREASE)}
    corners = [meet(lines['left'], lines['strip_top']), meet(lines['right'], lines['strip_top']),
               meet(lines['right'], lines['crease']), meet(lines['left'], lines['crease'])]

    # 2. the LCD's pitch in T3
    a = np.array([[1.0, col + dot * LCD_DOT_RATIO] for col, dot, _ in LCD_STROKES])
    b = np.array([x for _, _, x in LCD_STROKES], float)
    (x0, pitch3), *_ = np.linalg.lstsq(a, b, rcond=None)
    pitch_rms = float(np.sqrt(np.mean((a @ np.array([x0, pitch3]) - b) ** 2)))
    open3 = np.mean(LCD_T3_RIGHT) - np.mean(LCD_T3_LEFT)
    n_pitch = open3 / pitch3
    z3 = F_T3 / (pitch3 / LCD_PITCH)  # mm, T3's camera to the LCD (lens assumed as T1's)

    # 3. the width: the opening's fraction of the case's width in T1, the recess depth from its wall
    W = 430.0
    for _ in range(6):
        cam = Camera(corners, F_T1, PP_T1, W)
        uL = np.mean([cam.plane(p)[0] for p in LCD_T1_LEFT])
        uR = np.mean([cam.plane(p)[0] for p in LCD_T1_RIGHT])
        frac = (uR - uL) / W
        depths = []
        for (xt, yt), (xw, yw) in zip(LCD_T1_TOP[1:], LCD_T1_WALL):
            vt = cam.plane((xt, yt))[1]
            x = cam.meet_plane((xw, yw), np.array([0.0, 1.0, 0.0]), np.array([0.0, vt, 0.0]))
            depths.append(-x[2] * cam.up)
        depth = float(np.mean(depths))
        open_mm = n_pitch * LCD_PITCH * (z3 - depth) / z3
        W = open_mm / frac
    cam = Camera(corners, F_T1, PP_T1, W)
    W_nocorr = n_pitch * LCD_PITCH / frac
    D_rect = cam.D

    # 4. the bend, the rear edge, the plan depths
    side = SIDE
    (sx0, sy0), (sx1, sy1) = side['slope']
    slope = math.atan2(sy1 - sy0, sx1 - sx0)
    (rx0, ry0), (rx1, ry1) = side['rear_section']
    rear_tilt = math.atan2(ry0 - ry1, rx1 - rx0)  # rises toward the bend
    bend_uv = np.array([cam.plane(p) for p in BEND])
    v_bend = float(np.mean(bend_uv[:, 1]))
    bend_skew = float(np.polyfit(bend_uv[:, 0], bend_uv[:, 1], 1)[0])
    # the rear section: level but for its own tilt, meeting the slope at the bend; rearward direction e
    ang = slope + rear_tilt
    e = np.array([0.0, -math.cos(ang), -math.sin(ang) * cam.up])
    n_rear = np.cross(np.array([1.0, 0, 0]), e)
    x_bend = np.array([0.0, v_bend, 0.0])

    def rear_p(px):
        x = cam.meet_plane(px, n_rear, x_bend)
        return float(x[0]), float((x - x_bend) @ e) * math.cos(rear_tilt)  # u, plan mm behind the bend

    rear_edge_p = float(np.mean([rear_p(p)[1] for p in REAR_EDGE]))
    seen_depth = rear_edge_p + (D_rect - v_bend) * math.cos(slope)  # rear edge -> crease, plan
    s_side = (side['crease_x'] - side['rear_top_x']) / seen_depth   # side photo px/mm
    band = (side['rear_top_x'] - side['rear_bottom_x']) / s_side
    bevel = (side['front_x'] - side['crease_x']) / s_side
    bend_side = (side['bend_x'] - side['rear_top_x']) / s_side
    depth_total = band + seen_depth + bevel
    y_bend = band + rear_edge_p
    y_crease = y_bend + (D_rect - v_bend) * math.cos(slope)
    height_shell = (side['shell_bottom_y'] - side['top_y']) / s_side
    height_total = (side['tray_bottom_y'] - side['top_y']) / s_side

    def plan(px, h=0.0):
        u, v = cam.plane(px, h)
        return np.array([u, y_bend + (v - v_bend) * math.cos(slope)])

    def plan_rear(px):
        u, p = rear_p(px)
        return np.array([u, y_bend - p])

    def box(pts_px, h=0.0, rear=False):
        q = np.array([plan_rear(p) if rear else plan(p, h) for p in pts_px])
        return [r1(q[:, 0].min()), r1(q[:, 1].min()), r1(q[:, 0].max() - q[:, 0].min()), r1(q[:, 1].max() - q[:, 1].min())]

    def quad_corners(name):
        return QUADS[name]

    # local scale of T1 at a point (px per mm along u)
    def t1_scale(px):
        p0, p1 = plan(px), plan((px[0] + 20, px[1]))
        return 20 / np.hypot(*(p1 - p0))

    # 5. T3 -> T1 homography on the print (box centres), the window plate's offset
    src, dst, plate = [], [], []
    for text, b1, b3 in PRINT:
        if b1 is None:
            continue
        c1 = ((b1[0] + b1[2]) / 2, (b1[1] + b1[3]) / 2)
        c3 = ((b3[0] + b3[2]) / 2, (b3[1] + b3[3]) / 2)
        if text in ('METRONOME', 'VOLUME', 'STEREO'):
            plate.append((c3, c1))  # the window's print: off the panel's plane, its own offset
            continue
        src.append(c3)
        dst.append(c1)
    G = homog(src, dst)
    res = [np.hypot(*(apply(G, s) - np.array(d))) for s, d in zip(src, dst)]
    g_rms = float(np.sqrt(np.mean(np.square(res))))
    plate_off = np.mean([np.array(c1) - apply(G, c3) for c3, c1 in plate], 0)

    def t3_to_t1(p, on_plate=False):
        q = apply(G, p)
        return q + plate_off if on_plate else q

    out = {}
    out['about'] = ('Kawai R-100 top panel and rear, measured by tools/panel/measure.py from photos (docs/panel.md). '
                    'mm; origin the case\'s top-left corner seen from above (the rear face\'s foot, left end); x right, '
                    'y toward the front. Boxes are [x, y, w, h]. The panel\'s slope is drawn in plan: depths along it '
                    'times cos %.1f deg.' % math.degrees(slope))
    out['size'] = [r1(W), r1(depth_total)]
    # an independent check of depth over width: the side photo (depth over height) and the rear photo
    # (width over height), both from the case's top edge to the tray's bottom
    side_dh = (side['front_x'] - side['rear_bottom_x']) / (side['tray_bottom_y'] - side['top_y'])
    rear_w = np.mean([xr - xl for (xl, yl), (xr, yr) in zip(REAR_END_L[:3], REAR_END_R[:3])])
    rear_wh = rear_w / (REAR_TRAY['bottom_y'] - np.mean([y for _, y in REAR_TOP]))
    out['scale'] = {
        'width_mm': r1(W), 'width_without_recess_correction_mm': r1(W_nocorr), 'published_mm': [436, 251, 74],
        'lcd_pitch_px_T3': r2(pitch3), 'lcd_pitch_fit_rms_px': r2(pitch_rms), 'opening_pitches_T3': r2(n_pitch),
        'opening_fraction_of_width_T1': round(float(frac), 5), 'lcd_depth_below_opening_mm': r1(depth),
        'T3_distance_mm': r1(z3), 'T1_px_per_mm_at_lcd': r2(t1_scale((2000, 555))),
        'T1_f_assumed_px': F_T1, 'T1_f_from_right_angle_px': r1(cam.f_orth), 'T1_camera_height_mm': r1(abs(cam.C[2])),
        'calibration_line_rms_px': {k: r2(v) for k, v in rms.items()}, 'T3_to_T1_print_fit_rms_px': r2(g_rms),
        'T3_to_T1_print_points': len(src), 'window_plate_offset_px': [r1(plate_off[0]), r1(plate_off[1])],
        'depth': {'rear_face_band': r1(band), 'rear_edge_to_bend': r1(rear_edge_p), 'bend_side_photo': r1(bend_side),
                  'bend_to_crease': r1(y_crease - y_bend), 'bevel': r1(bevel), 'total': r1(depth_total),
                  'bend_skew_mm_per_mm': round(bend_skew, 4)},
        'height': {'shell': r1(height_shell), 'with_tray': r1(height_total)},
        'slope_deg': r1(math.degrees(slope)), 'rear_section_tilt_deg': r1(math.degrees(rear_tilt)),
        'depth_over_width': {'T1': round(depth_total / W, 3), 'side_and_rear_photos': round(side_dh / rear_wh, 3),
                             'published': round(251 / 436, 3)},
    }

    # 6. colours by face
    C = {k: rgb(v) for k, v in COLOURS.items()}
    out['colours'] = {
        'case': C['panel'], 'panel': C['panel'], 'rear_section': C['rear_section'], 'key': C['key'], 'key_ink': None,
        'rocker': C['rocker'], 'pad': C['pad'], 'start': C['start'], 'stop': C['stop'], 'legend': C['legend'],
        'print_orange': C['print_orange'], 'strip': C['strip'], 'strip_ink': C['strip_ink'], 'window': C['window'],
        'knob': C['knob'], 'knob_mark': C['knob_mark'], 'slot': C['slot'], 'lip': C['lip'],
        'about': 'mean of the face\'s median in T1 and in T3 (per-photo values in measure.py COLOURS). '
                 'key_ink: none; no key carries print, every legend is on the panel.'}

    # 7. the LCD, the window, the slot
    def edge_box(left, right, top, bottom, h=0.0):
        L_, R_, T_, B_ = line_h(left), line_h(right), line_h(top), line_h(bottom)
        return box([meet(L_, T_), meet(R_, T_), meet(R_, B_), meet(L_, B_)], h)

    opening = edge_box(LCD_T1_LEFT, LCD_T1_RIGHT, LCD_T1_TOP, LCD_T1_BOTTOM)
    block_w = 16 * LCD_PITCH - (LCD_PITCH - LCD_CHAR[0])
    block_h = LCD_ROW_PITCH + LCD_CHAR[1]
    out['lcd'] = {
        'opening': opening, 'glass': opening,
        'chars': [r1(opening[0] + (opening[2] - block_w) / 2), r1(opening[1] + (opening[3] - block_h) / 2), r1(block_w), r1(block_h)],
        'pitch': LCD_PITCH, 'char': list(LCD_CHAR), 'row_pitch': LCD_ROW_PITCH,
        'lit': C['lcd_lit'], 'ink': C['lcd_ink'], 'off': C['lcd_off'],
        'depth': r1(depth),
        'about': 'opening = the window\'s cut-out; seen from above the glass fills it. chars: 16 x 2 at the standard '
                 'module\'s pitch, centred across (T3: equal margins to 0.1 mm), centred down (not measured).'}
    out['window'] = edge_box(WIN_LEFT, WIN_RIGHT, WIN_TOP, WIN_BOTTOM)
    out['cart_slot'] = edge_box(SLOT_LEFT, SLOT_RIGHT, SLOT_TOP, SLOT_BOTTOM)

    # 8. LEDs
    led_d = np.mean([2 * r / t1_scale(LEDS_PX[k]) for k, r in LED_R_T1.items()])
    out['led'] = {'d': r1(led_d), 'on': C['led_on_red'], 'off': C['led_off_red'], 'off_green': C['led_off_green'],
                  'on_green': None,
                  'about': 'd: the bezel, circle fits in T1. PLAY BACK\'s LED is green (its lens, both photos); never lit in '
                           'any photo, so its lit colour is not measured. The others are red; on = T3\'s lit PATTERN, INST 1. '
                           'Names are ids: the panel prints PATTERN .. PAN., PLAY BACK, REC., SAVE/LOAD and TEMPO beside '
                           'their LEDs; the three right of INST. SELECT and the two right of ERASE/NOTE carry no print '
                           '(numbered top to bottom).'}
    leds = []
    for k, p in LEDS_PX.items():
        c = plan(p, HEIGHT['led'])
        leds.append({'led': LED_NAMES[k], 'c': [r1(c[0]), r1(c[1])], 'colour': 'green' if k == 'PLAYBACK' else 'red'})
    out['leds'] = leds

    # 9. keys, rockers, pads: boxes at their heights; rows and columns are means
    def qbox(name, h):
        return box(quad_corners(name), h)

    keys = {}
    for k in KEY_IDS:
        h = HEIGHT['start'] if k in ('start', 'stop') else HEIGHT['key']
        keys[k] = qbox(k, h)
    spread = {}

    # the keypad: columns (7 4 1 <), (8 5 2 0), (9 6 3 >); rows; and the TEMPO row; the GROUP column; START/STOP
    grid = [['k7', 'k8', 'k9'], ['k4', 'k5', 'k6'], ['k1', 'k2', 'k3'], ['kdec', 'k0', 'kinc'], ['tempo', 'timing', 'tap']]
    for group in (sum(grid[:4], []), grid[4], ['group', 'multi', 'inst', 'erase'], ['start', 'stop']):
        bs = [keys[n] for n in group]
        w, hh = np.mean([b[2] for b in bs]), np.mean([b[3] for b in bs])
        for n in group:
            keys[n] = [keys[n][0], keys[n][1], r1(w), r1(hh)]
    for row in grid:
        y = np.mean([keys[n][1] for n in row])
        spread['row ' + ' '.join(row)] = r2(max(abs(keys[n][1] - y) for n in row))
        for n in row:
            keys[n][1] = r1(y)
    for ci in range(3):
        col = [grid[ri][ci] for ri in range(4)]
        x = np.mean([keys[n][0] for n in col])
        spread['col ' + ' '.join(col)] = r2(max(abs(keys[n][0] - x) for n in col))
        for n in col:
            keys[n][0] = r1(x)
    xg = np.mean([keys[n][0] for n in ('group', 'multi', 'inst', 'erase')])
    y_ss = np.mean([keys[n][1] for n in ('start', 'stop')])
    for n in ('start', 'stop'):
        keys[n][1] = r1(y_ss)
    out['keys'] = [{'key': KEY_IDS[k], 'name': KEY_NAMES[k], 'legend': [], 'box': keys[k]} for k in KEY_IDS]

    rk = [qbox('rocker%d' % i, HEIGHT['rocker']) for i in range(1, 9)]
    ry, rw, rh = np.mean([b[1] for b in rk]), np.mean([b[2] for b in rk]), np.mean([b[3] for b in rk])
    spread['rockers y'] = r2(max(abs(b[1] - ry) for b in rk))
    out['rockers'] = [{'n': i + 1, 'box': [b[0], r1(ry), r1(rw), r1(rh)]} for i, b in enumerate(rk)]
    pd = [qbox('pad%d' % i, HEIGHT['pad']) for i in range(8)]
    py_, pw, ph = np.mean([b[1] for b in pd]), np.mean([b[2] for b in pd]), np.mean([b[3] for b in pd])
    spread['pads y'] = r2(max(abs(b[1] - py_) for b in pd))
    spread['pads w, h'] = [r2(np.ptp([b[2] for b in pd])), r2(np.ptp([b[3] for b in pd]))]
    out['pads'] = [{'pad': i, 'name': nm, 'box': [b[0], r1(py_), r1(pw), r1(ph)]}
                   for i, (b, nm) in enumerate(zip(pd, ['BD', 'SD', 'TOM HI', 'TOM MID', 'TOM LO', 'HH', 'RIDE', 'CRASH']))]
    pitch_x = np.diff([b[0] for b in pd])
    out['scale']['pad_pitch_mm'] = [r2(np.mean(pitch_x)), r2(np.ptp(pitch_x))]
    out['scale']['row_col_spread_mm'] = spread

    # 10. print
    key_centres = {k: (b[0] + b[2] / 2) for k, b in keys.items()}
    prints = []
    two_line = {}
    for i, (text, b1, b3) in enumerate(PRINT):
        on_plate = text in ('METRONOME', 'VOLUME', 'STEREO')
        if b1 is None or on_plate:  # the window's print: all four lines from T3 (T1's glare), on the plate's offset
            pts = [t3_to_t1(p, True) for p in corners_of(b3)]
        else:
            pts = corners_of(b1)
        bx = box(pts)
        prints.append({'text': text, 'box': bx, 'cap': r2(bx[3]), 'align': 'left', 'colour': 'legend'})
    # align: a line is centred when its centre is within 1.2 mm of the centre of a key right under/over it,
    # and narrower than the key
    for p in prints:
        cx = p['box'][0] + p['box'][2] / 2
        for k, b in keys.items():
            kc = b[0] + b[2] / 2
            near = abs((p['box'][1] + p['box'][3] / 2) - (b[1] + b[3] / 2)) < b[3] / 2 + 8
            if near and abs(cx - kc) < 1.2 and p['box'][2] < b[2]:
                p['align'] = 'centre'
    # two-line labels: the lines share their left edge or their centre, whichever agrees better
    for a_, b_ in zip(prints, prints[1:]):
        if 0 < b_['box'][1] - a_['box'][1] < 4.5 and abs(b_['box'][0] - a_['box'][0]) < 3 and a_['align'] == b_['align'] == 'left':
            dl = abs(a_['box'][0] - b_['box'][0])
            dc = abs((a_['box'][0] + a_['box'][2] / 2) - (b_['box'][0] + b_['box'][2] / 2))
            if dc < dl - 0.3:
                a_['align'] = b_['align'] = 'centre'
    # the strip's digits, dark on orange, centred
    for i, b in enumerate(STRIP_DIGITS_PX):
        bx = box(corners_of(b))
        prints.append({'text': str(i + 1), 'box': bx, 'cap': r2(bx[3]), 'align': 'centre', 'colour': 'strip_ink'})
    out['print'] = prints

    # 11. note symbols
    notes = []
    for i in range(8):
        for row in ('upper', 'lower'):
            bx = box(corners_of(NOTES_PX['%d_%s' % (i, row)]))
            name = NOTE_SYMBOLS[i] if row == 'upper' else 'triplet ' + NOTE_SYMBOLS[i]
            notes.append({'pad': i, 'symbol': name, 'box': bx, 'colour': 'print_orange'})
    out['note_symbols'] = notes

    # 12. lines (rules)
    rule_w = RULE_T3_PX / (pitch3 / LCD_PITCH)
    L = []

    def seg(p0, p1, colour='legend', w=rule_w):
        a_, b_ = plan(p0), plan(p1)
        L.append([r1(a_[0]), r1(a_[1]), r1(b_[0]), r1(b_[1]), r2(w), colour])

    R = RULES_PX
    grid_pairs = [(R[0], R[1]), (R[2], R[3]), (R[4], R[5]), (R[6], R[7]), (R[8], R[9])]
    for (lng, sht), end3 in zip(grid_pairs, RULE_ENDS_T3['grid']):
        pts = [(lng[0], lng[1]), (lng[2], lng[3]), (sht[0], sht[1]), (sht[2], sht[3])]
        l_ = line_h(pts)
        xe = t3_to_t1(end3)[0]
        y_at = lambda x: -(l_[0] * x + l_[2]) / l_[1]
        seg((sht[0], y_at(sht[0])), (xe, y_at(xe)))
    for r in (R[10], R[11], R[12], R[14], R[15]):  # the MULTI column: above LEVEL .. under PAN.
        seg((r[0], r[1]), (r[2], r[3]))
    for r, end3 in zip((R[16], R[17], R[19], R[20]), RULE_ENDS_T3['pads']):  # the pad legends' rows
        a_ = (r[3] - r[1]) / (r[2] - r[0])
        xe = t3_to_t1(end3)[0]
        seg((r[0], r[1]), (xe, r[1] + a_ * (xe - r[0])))
    for r in (R[13], R[18]):  # the keypad's rules: over the TEMPO row, under it
        seg((r[0], r[1]), (r[2], r[3]))
    nl = line_h(NOTE_LINE)
    ny = lambda x: -(nl[0] * x + nl[2]) / nl[1]
    seg((NOTE_LINE_ENDS_X[0], ny(NOTE_LINE_ENDS_X[0])), (NOTE_LINE_ENDS_X[1], ny(NOTE_LINE_ENDS_X[1])), 'print_orange')
    out['lines'] = L
    out['strip'] = box([meet(line_h(STRIP_TOP), np.array([1.0, 0, -STRIP_ENDS_X[0]])),
                        meet(line_h(STRIP_TOP), np.array([1.0, 0, -STRIP_ENDS_X[1]])),
                        meet(line_h(STRIP_BOT), np.array([1.0, 0, -STRIP_ENDS_X[1]])),
                        meet(line_h(STRIP_BOT), np.array([1.0, 0, -STRIP_ENDS_X[0]]))])

    # 13. knobs
    knobs = []
    s3 = None
    for kid, name, lab in (('metronome', 'METRONOME VOLUME', ('METRONOME', 'VOLUME')), ('volume', 'STEREO VOLUME', ('STEREO', 'VOLUME'))):
        k = KNOB_T3[kid]
        A_, B_ = [], []
        for p, q in k['ticks']:
            d_ = np.subtract(q, p)
            nrm = np.array([-d_[1], d_[0]]) / np.hypot(*d_)
            A_.append(nrm)
            B_.append(nrm @ np.array(p))
        c3 = np.linalg.lstsq(np.array(A_), np.array(B_), rcond=None)[0]
        c = plan(t3_to_t1(c3, True))
        # T3's local scale at the knob (px per plan mm)
        q0, q1 = plan(t3_to_t1(c3, True)), plan(t3_to_t1(c3 + np.array([20.0, 0]), True))
        s3k = 20 / np.hypot(*(q1 - q0))
        ticks = []
        for p, q in k['ticks']:
            pi, po = plan(t3_to_t1(p, True)), plan(t3_to_t1(q, True))
            if np.hypot(*(pi - c)) > np.hypot(*(po - c)):
                pi, po = po, pi
            ang = math.degrees(math.atan2(po[0] - c[0], -(po[1] - c[1])))
            ticks.append({'angle': r1(ang), 'r': [r1(np.hypot(*(pi - c))), r1(np.hypot(*(po - c)))]})
        ticks.sort(key=lambda t: t['angle'])
        (p0, p1) = k['pointer']
        plen = np.hypot(*np.subtract(p1, p0))
        knob = {'id': kid, 'name': name, 'c': [r1(c[0]), r1(c[1])], 'ring_d': r1(2 * k['ring_r'] / s3k),
                'scale': ticks, 'pointer': {'from': 0.0, 'to': 1.0, 'width': r2(k['pointer_px'] / plen / s3k)}}
        lab_boxes = [p['box'] for p in prints if p['text'] in lab and p['box'][0] < c[0] and abs(p['box'][1] - c[1]) < 12]
        lab_boxes = sorted(lab_boxes, key=lambda b: abs(b[0] + b[2] - c[0]))[:2]
        if lab_boxes:
            x0_ = min(b[0] for b in lab_boxes)
            y0_ = min(b[1] for b in lab_boxes)
            knob['label'] = [r1(x0_), r1(y0_), r1(max(b[0] + b[2] for b in lab_boxes) - x0_), r1(max(b[1] + b[3] for b in lab_boxes) - y0_)]
        knobs.append(knob)
    # the knobs' cap: T1's METRONOME cap, its height from its parallax against the knob's axis
    cx, cy, cr = KNOB_CAP_T1
    axis = np.array(knobs[0]['c'])
    hs = np.linspace(0, 40, 401)
    errs = [np.hypot(*(plan((cx, cy), h) - axis)) for h in hs]
    h_cap = float(hs[int(np.argmin(errs))])
    cap_d = np.hypot(*(plan((cx + cr, cy), h_cap) - plan((cx - cr, cy), h_cap)))
    for kn in knobs:
        kn['d'] = r1(cap_d)
    out['knobs'] = knobs
    out['scale']['knob_cap_height_mm'] = r1(h_cap)
    out['scale']['knob_cap_axis_miss_mm'] = r1(min(errs))

    # 14. logos (on the rear section)
    kawai = box(corners_of(LOGO_KAWAI), rear=True)
    tag = box(corners_of(LOGO_TAGLINE), rear=True)
    maker = [min(kawai[0], tag[0]), kawai[1], r1(max(kawai[0] + kawai[2], tag[0] + tag[2]) - min(kawai[0], tag[0])),
             r1(tag[1] + tag[3] - kawai[1])]
    # The boxes above are the photo's pixel rectangles through the camera; on the rear plane that map
    # shears and turns them, so they come out larger than the print. The places take the print's own
    # extent instead, from the artwork traced on the rectified photos (private/r100/artwork/make.py:
    # its ink within 0.2 mm of T1's rectified print), the larger boxes kept as 'photo_box'.
    INK = {'maker': [23.4, 33.3, 42.4, 13.5], 'KAWAI': [23.5, 33.3, 42.2, 10.1], 'DIGITAL DRUM MACHINE': [23.4, 43.6, 42.4, 3.2],
           'name': [71.8, 33.3, 76.4, 13.2]}
    out['logos'] = [{'place': 'maker', 'box': INK['maker'], 'photo_box': maker,
                     'parts': {'KAWAI': INK['KAWAI'], 'DIGITAL DRUM MACHINE': INK['DIGITAL DRUM MACHINE']}},
                    {'place': 'name', 'box': INK['name'], 'photo_box': box(corners_of(LOGO_R100), rear=True)}]

    # 15. faces (plan bands, full width), colours by face
    out['faces'] = [
        {'face': 'rear face (leans back, seen from above)', 'y': [0.0, r1(band)], 'colour': C['panel']},
        {'face': 'rear section (level)', 'y': [r1(band), r1(y_bend)], 'colour': C['rear_section']},
        {'face': 'slope (the panel, %.1f deg)' % math.degrees(slope), 'y': [r1(y_bend), r1(y_crease)], 'colour': C['panel']},
        {'face': 'front bevel and lip (black)', 'y': [r1(y_crease), r1(depth_total)], 'colour': C['lip']},
    ]

    # 16. fonts: the printed widths against Helvetica Bold at the measured cap height
    ratios = []
    for p in prints:
        t = p['text']
        if p['colour'] != 'legend' or len(t) < 4 or any(ch not in HELV_ADV for ch in t) or '  ' in t:
            continue
        if t.startswith(('B D', 'S D')):
            continue  # letter-spaced
        nat = ink_width_units(t) / 720.0 * p['cap']
        ratios.append(p['box'][2] / nat)
    caps = [p['cap'] for p in prints if p['colour'] == 'legend' and p['text'] not in ('METRONOME', 'VOLUME', 'STEREO')
            and len(p['text']) > 1]
    out['fonts'] = {
        'legend': 'Helvetica Bold caps (upright), white',
        'cap': r2(np.median(caps)), 'cap_range': [r2(np.percentile(caps, 10)), r2(np.percentile(caps, 90))],
        'squeeze': r2(np.median(ratios)), 'squeeze_spread': [r2(np.percentile(ratios, 10)), r2(np.percentile(ratios, 90))],
        'about': 'cap = the box height of each line (no descenders in the panel\'s print); squeeze = printed width over '
                 'Helvetica Bold\'s at that cap height, median of %d lines. The pad legends\' digits are a flagged 1 and '
                 'letter-spaced (B D 1, S D 2: printed so). Window print (METRONOME VOLUME, STEREO VOLUME) the same face.' % len(ratios)}

    # 17. the rear
    WIDTH[0] = W
    out['rear'] = rear()
    print(json.dumps(out, indent=1))


def rear():
    """RE straight on: a similarity (scale from the width: the rear face spans the case's width W;
    roll from the jack rows, which run level on the unit)."""
    up_row = [REAR_JACKS[k] for k in ('TAPE/CLK IN', 'TAPE OUT', 'HH', 'START/STOP', 'TRIG.OUT', 'METRO.')]
    lo_row = [REAR_JACKS[k] for k in ('PHONES', 'R', '7', '6', '4', '3', '2', '1')]
    # a common slope for both rows
    xs = np.array([p[0] for p in up_row + lo_row])
    ys = np.array([p[1] for p in up_row + lo_row])
    grp = np.array([0] * len(up_row) + [1] * len(lo_row))
    a = np.column_stack([xs, grp == 0, grp == 1]).astype(float)
    roll, yu, yl = np.linalg.lstsq(a, ys, rcond=None)[0]
    th = math.atan(roll)

    def rot(p):
        x, y = p
        return np.array([x * math.cos(th) + y * math.sin(th), -x * math.sin(th) + y * math.cos(th)])

    el, er = line_h([rot(p) for p in REAR_END_L]), line_h([rot(p) for p in REAR_END_R])
    top = line_h([rot(p) for p in REAR_TOP])
    bot = line_h([rot(p) for p in REAR_SHELL_BOTTOM])
    tl, tr = meet(el, top), meet(er, top)
    bl, br = meet(el, bot), meet(er, bot)
    W = WIDTH[0]
    s = (tr[0] - tl[0]) / W  # px per mm at the top edge
    org = tl

    def m(p):
        q = rot(p) - org
        return [r1(q[0] / s), r1(q[1] / s)]

    def mb(b):
        a_, b_ = m((b[0], b[1])), m((b[2], b[3]))
        return [a_[0], a_[1], r1(b_[0] - a_[0]), r1(b_[1] - a_[1])]

    # RE <- rear2: scale and offset from the jack pairs
    A_, B_ = [], []
    for (x2, y2), (x1, y1) in REAR2_PAIRS:
        A_ += [[x2, 1, 0], [y2, 0, 1]]
        B_ += [x1, y1]
    sc, ox, oy = np.linalg.lstsq(np.array(A_, float), np.array(B_, float), rcond=None)[0]
    pair_rms = float(np.sqrt(np.mean([(sc * x2 + ox - x1) ** 2 + (sc * y2 + oy - y1) ** 2 for (x2, y2), (x1, y1) in REAR2_PAIRS])))
    to_re = lambda b: (sc * b[0] + ox, sc * b[1] + oy, sc * b[2] + ox, sc * b[3] + oy)

    jacks = []
    upper = ('TAPE/CLK IN', 'TAPE OUT', 'CLK OUT', 'HH', 'START/STOP', 'TRIG.OUT', 'METRO.')
    J = {k: (x, y, r) for k, (x, y, r) in REAR_JACKS.items()}
    # poor fits: y from the row's line; x from the evenly spaced neighbours (8 one pitch left of 7;
    # 5 between 6 and 4; CLK OUT between TAPE OUT and HH); L(MONO) keeps its fitted x
    fix_x = {'8': 2 * J['7'][0] - J['6'][0], '5': (J['6'][0] + J['4'][0]) / 2, 'CLK OUT': (J['TAPE OUT'][0] + J['HH'][0]) / 2}
    hole_r = float(np.median([r for k, (x, y, r) in J.items() if k not in REAR_JACKS_POOR]))
    for k, (x, y, r) in J.items():
        if k in REAR_JACKS_POOR:
            x = fix_x.get(k, x)
            y = (yu if k in upper else yl) + roll * x
        jacks.append({'name': k, 'kind': 'jack6.3', 'c': m((x, y)), 'd': r1(2 * hole_r / s)})  # the hole (the bush's bore)
    for k, (x, y, r) in REAR_DINS.items():
        jacks.append({'name': k, 'kind': 'din5', 'c': m((x, y)), 'd': r1(2 * r / s)})
    jacks.append({'name': 'POWER', 'kind': 'power', 'box': mb(REAR_POWER)})
    jacks.append({'name': 'AC cord', 'kind': 'cord', 'about': 'leaves under the panel at the left end (no inlet)'})
    labels = []
    for text, b in REAR_LABELS:
        if b is None:
            b = to_re(REAR2_LABELS[text])
        bx = mb(b)
        labels.append({'text': text, 'box': bx, 'cap': bx[3]})
    nt, nb_ = line_h([rot(p) for p in NOTICE_TOP]), line_h([rot(p) for p in NOTICE_BOTTOM])
    nl_, nr = line_h([rot(p) for p in NOTICE_LEFT]), line_h([rot(p) for p in NOTICE_RIGHT])
    ntl, nbr = meet(nl_, nt) , meet(nr, nb_)
    q0, q1 = (ntl - org) / s, (nbr - org) / s
    notice = {'box': [r1(q0[0]), r1(q0[1]), r1(q1[0] - q0[0]), r1(q1[1] - q0[1])], 'lines': []}
    for text, b, lead in NOTICE_LINES:
        bx = mb(b)
        e = {'text': text, 'box': bx}
        if lead:
            lb = mb(lead[1])
            e['lead'] = {'text': lead[0], 'box': lb, 'cap': lb[3]}
        notice['lines'].append(e)
    tray = {'inset': r1((rot((REAR_TRAY['left_x'], REAR_TRAY['left_y']))[0] - org[0]) / s),
            'bottom': r1((rot((1700, REAR_TRAY['bottom_y']))[1] - org[1]) / s)}
    corner = rot((REAR_CORNER['end_x_at_1500'], 1500)) - org
    # corner radius from one point: the end 35 px under the top sits `inset` px inside the straight end
    inset = (corner[0] - (meet(el, np.array([0, 1.0, -rot((0, 1500))[1]]))[0] - org[0]))
    dy = rot((0, 1500))[1] - org[1]
    rr = None
    if inset > 0:
        # solve r - sqrt(r^2 - (r - dy)^2) = inset for r
        for rc in np.linspace(dy, 300, 2000):
            if rc - math.sqrt(max(rc * rc - (rc - dy) ** 2, 0)) <= inset:
                rr = rc
                break
    return {
        'about': 'seen from behind, straight on, drawn flat; origin the rear face\'s top-left corner (POWER end). Scale: '
                 'the face\'s top edge = the case\'s width (%.1f px/mm). Roll %.2f deg from the jack rows. Labels the mains '
                 'cord hides in RE from r100-rear-afz2576135.jpg (mapped on 5 jacks, %.1f px rms).' % (s, math.degrees(th), pair_rms),
        'size': [r1(WIDTH[0]), r1((bl[1] - tl[1]) / s)],
        'bottom_width': r1((br[0] - bl[0]) / s),
        'corner_r': r1(rr / s) if rr else None,
        'tray': tray,
        'jacks': jacks,
        'screws': [{'c': m((x, y)), 'd': r1(2 * r / s)} for x, y, r in REAR_SCREWS],
        'labels': labels,
        'groups': [
            {'text': 'MIDI', 'dashes': 'MIDI —— THRU —— OUT —— IN', 'from': labels[3]['box'][0], 'to': r1(labels[6]['box'][0] + labels[6]['box'][2])},
            {'text': 'PHONES', 'dashes': '— PHONES', 'from': labels[15]['box'][0], 'to': r1(labels[15]['box'][0] + labels[15]['box'][2])},
            {'text': 'OUTPUTS', 'dashes': 'L(MONO) —— OUTPUTS —— 8 ... 1 —', 'from': labels[17]['box'][0],
             'to': r1(labels[-1]['box'][0] + labels[-1]['box'][2])},
        ],
        'lines': [[*m((x0, y)), *m((x1, y)), 'legend'] for x0, x1, y in REAR_DASHES],
        'power_label': {'text': 'POWER', 'on': 'ON', 'off': 'OFF'},
        'notice': notice,
    }


WIDTH = [None]

if __name__ == '__main__':
    main()
