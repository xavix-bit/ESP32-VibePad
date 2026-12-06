// ============================================================================
// ESP32-VibePad 可拔插磁吸无线领夹麦外壳 (Seeed XIAO ESP32S3 + INMP441 + 502025)
// 内部容纳：XIAO ESP32S3 (21x17.5mm) + U.FL 天线 + INMP441 (Ø14mm) + 502025 250mAh
//           + SS12D07VG3 侧拨开关 + 2P 磁吸 Pogo Pin 母座 + Ø10x2mm 强磁铁
// 打印方式：前壳、后盖均平放 0 支撑打印！
// ============================================================================

show_which = "assembled"; // [assembled, mic_front, mic_back]
$fn = 48;

mic_w = 27.0;   // 宽 X (mm，内腔 23mm，轻松装下 21mm XIAO 与 19.5x27.5mm 250mAh 电池)
mic_h = 46.0;   // 高 Y (mm，小巧如大疆 Mic Mini 般精致)
mic_d = 16.5;   // 厚 Z (mm，轻松容纳 7.9mm 磁吸 Pogo Pin + XIAO + 电池 + INMP441)
wall  = 2.0;
r_out = 5.0;
eps   = 0.02;

// 2P 磁吸 Pogo Pin 母座实测开口 (实测本体 14.3 x 7.9mm，单边留 0.15mm 装配间隙)
pogo_slot_w = 14.6;
pogo_slot_d = 8.2;

module rbox(w, h, d, r) {
    hull() {
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (w/2 - r), sy * (h/2 - r), 0])
                cylinder(r = r, h = d);
    }
}

// 前壳 (顶部焦糖橙风复古圆形拾音孔阵 + 底部 2P 磁吸充电槽 + 左侧拨动开关槽)
module mic_front() {
    difference() {
        rbox(mic_w, mic_h, mic_d - 2.6, r_out);
        // 内部大空间
        translate([0, 0, 2.0])
            rbox(mic_w - 2*wall, mic_h - 2*wall, mic_d, max(1.0, r_out - wall));

        // 正面上半部：博朗风 7 孔圆形拾音阵列 (正对 INMP441 拾音孔)
        translate([0, 10.5, -eps]) {
            cylinder(d = 2.0, h = 3.0);
            for (a = [0 : 60 : 300])
                rotate([0, 0, a]) translate([4.2, 0, 0]) cylinder(d = 1.8, h = 3.0);
        }

        // 底部：2P 磁吸 Pogo Pin 充电口 (实测 14.3x7.9mm -> 开孔 14.6x8.2mm)
        translate([-pogo_slot_w/2, -mic_h/2 - eps, 4.2])
            cube([pogo_slot_w, wall + 2.0, pogo_slot_d]);

        // 左侧：SS12D07VG3 迷你电源拨动开关槽 (串联在电池红线上，不用时彻底断电省电)
        translate([-mic_w/2 - eps, -6.0, 6.2])
            cube([wall + 2.0, 7.5, 3.6]);

        // 顶部居中：XIAO 备用 Type-C 刷机/充电口
        translate([-5.0, mic_h/2 - wall - 1.0, 4.0])
            cube([10.0, wall + 2.5, 4.5]);
    }
}

// 后盖 (带 Ø10.4 x 2.2mm 强磁铁沉孔，可隔着衣服磁吸当领夹麦!)
module mic_back() {
    difference() {
        union() {
            rbox(mic_w, mic_h, 2.6, r_out);
            // 止口卡边
            translate([0, 0, 2.4])
                difference() {
                    rbox(mic_w - 2*wall - 0.5, mic_h - 2*wall - 0.5, 2.0, max(1.0, r_out - wall - 0.25));
                    translate([0, 0, -0.5])
                        rbox(mic_w - 2*wall - 2.6, mic_h - 2*wall - 2.6, 3.0, max(0.5, r_out - wall - 1.3));
                }
        }
        // 内侧中心磁铁定位沉槽 (Ø10.4mm，放 10x2mm 钕铁硼磁铁)
        translate([0, -2.0, 0.8])
            cylinder(d = 10.4, h = 2.2);
    }
}

if (show_which == "mic_front") {
    mic_front();
} else if (show_which == "mic_back") {
    mic_back();
} else {
    color("#EFEAE0") mic_front();
    translate([0, 0, mic_d + 1.0]) rotate([180, 0, 0]) color("#D86828") mic_back();
}
