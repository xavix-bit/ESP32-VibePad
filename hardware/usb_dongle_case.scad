// ============================================================================
// ESP32-VibePad 2.4G USB 接收器 U 盘外壳 (ESP32-S3-Zero + USB-A转Type-C直头转接头)
// 实测尺寸：总长 54.1mm (含 12.5mm 银色 USB-A 公头)，转接头厚 7mm，S3-Zero 23.5x18mm
// 打印方式：上下盖平放 0 支撑打印，扣合后点微量 B-7000 胶即成极简博朗风 U 盘！
// ============================================================================

show_which = "assembled"; // [assembled, top_shell, bot_shell]
$fn = 48;

body_l = 45.0;  // 外壳总长 X (包容 41.6mm 内部电路 + 2.4mm 尾壁)
body_w = 23.6;  // 外壳总宽 Y (内腔 19.6mm 轻松容纳 18mm S3-Zero)
body_h = 12.6;  // 外壳总高 Z (内腔 9.0mm 轻松容纳 7mm 转接头)
wall   = 2.0;
r_out  = 3.5;
eps    = 0.02;

module rbox(l, w, h, r) {
    hull() {
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (l/2 - r), sy * (w/2 - r), 0])
                cylinder(r = r, h = h);
    }
}

// 下壳 (承载 S3-Zero + 转接头，带银色 USB-A 出口 + 实体阶梯止口，0 悬空 0 支撑)
module bot_shell() {
    difference() {
        rbox(body_l, body_w, body_h / 2 + 1.0, r_out);
        // 内部容腔
        translate([0, 0, 1.8])
            rbox(body_l - 2*wall, body_w - 2*wall, body_h, max(1.0, r_out - wall));
        // 前端银色 USB-A 金属公头出口 (14 x 6.5mm)
        translate([body_l/2 - wall - 1.0, -7.0, 2.2])
            cube([wall + 3.0, 14.0, 8.0]);
    }
    // 阶梯定位止口：直接长在 2.0mm 实心侧壁内半侧正上方，100% 实心支撑绝不悬空！
    difference() {
        translate([0, 0, body_h / 2 + 0.8])
            rbox(body_l - 2.2, body_w - 2.2, 1.4, max(1.0, r_out - 1.1));
        translate([0, 0, body_h / 2 + 0.5])
            rbox(body_l - 2*wall, body_w - 2*wall, 2.5, max(1.0, r_out - wall));
        translate([body_l/2 - wall - 3.0, -7.5, body_h / 2])
            cube([6.0, 15.0, 4.0]);
    }
}

// 上盖 (带博朗风装饰微槽 + 状态灯透光孔 + 匹配阶梯凹槽)
module top_shell() {
    difference() {
        rbox(body_l, body_w, body_h / 2 - 0.6, r_out);
        translate([0, 0, 1.6])
            rbox(body_l - 2*wall, body_w - 2*wall, body_h, max(1.0, r_out - wall));
        // 顶部结合面阶梯止口槽 (与下壳止口严丝合缝咬合)
        translate([0, 0, body_h / 2 - 2.0])
            rbox(body_l - 1.8, body_w - 1.8, 1.8, max(1.0, r_out - 0.9));
        // 前端银色 USB-A 上半缺口
        translate([body_l/2 - wall - 1.0, -7.0, 2.0])
            cube([wall + 3.0, 14.0, 6.0]);
        // 顶部 3 条极简博朗防滑饰槽
        for (i = [-1, 0, 1]) {
            translate([-8.0 + i * 4.5, 0, -eps])
                hull() {
                    translate([0, -5.0, 0]) cylinder(d = 1.4, h = 0.7);
                    translate([0,  5.0, 0]) cylinder(d = 1.4, h = 0.7);
                }
        }
        // RGB 状态灯小孔
        translate([-15.0, 0, -eps]) cylinder(d = 2.4, h = 3.0);
    }
}

if (show_which == "bot_shell") {
    bot_shell();
} else if (show_which == "top_shell") {
    top_shell();
} else {
    color("#EFEAE0") bot_shell();
    translate([0, 0, body_h + 1.0]) rotate([180, 0, 0]) color("#EFEAE0") top_shell();
}
