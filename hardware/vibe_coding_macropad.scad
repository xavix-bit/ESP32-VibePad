// ============================================================================
// Vibe Coding AI Console (v2 旗舰工业设计版：三明治撞色中框 + 悬浮内收底座)
// 设计语言：Dieter Rams / Teenage Engineering 桌面仪器美学
// 升级亮点：
//   1) 独立「撞色中框 accent_ring()」：无需多色打印机，单独打印橙色/薄荷青中框夹在中间，
//      立刻拥有千元客制化键盘的高级层次与色彩变化！
//   2) 「悬浮内收底座」：底壳底部 3.2 mm 大角度 45° 内收切角，形成桌面悬浮阴影，彻底告别厚重感！
//   3) 「一体化仪表盘凹槽」：顶部左 OLED + 中磁吸无线麦 + 右金属旋钮收束在同一条浅凹仪表区，
//      下方 8 颗按键嵌在精致倒角按键框内，整体构图极其协调优雅！
//   4) 全部 4 个打印件 (top_case / accent_ring / bottom_tray / dock_cup) 100% 零支撑！
// ============================================================================

// ==================== 1. 渲染模式与设计师配色切换 ====================
// 可选值:
//   "assembled"   - 【默认先看】整机三色旗舰渲染预览 (改 dock_mic_lift=16 看磁吸触点，0 看合体)
//   "top_case"    - 上盖 (翻转贴床，0 支撑，导出 top_case.stl)
//   "accent_ring" - 独立撞色中框 (平放，10 分钟打完，0 支撑，导出 accent_ring.stl)
//   "bottom_tray" - 7° 悬浮内收底壳 (底面贴床，0 支撑，导出 bottom_tray.stl)
//   "dock_cup"    - 2P 磁吸充电麦槽托杯 (0 支撑，导出 dock_cup.stl)
show_which = "assembled"; // [assembled, top_case, accent_ring, bottom_tray, dock_cup]

// 3 套精选设计师配色预览 (在右侧“定制”面板下拉框直接点选，不影响 STL 导出):
//   braun - 【当前默认】博朗/洛斐 复古暖白风：暖象牙白上盖 + 焦糖橙中框 + 暖砂灰底座 + 银旋钮
//   te    - Teenage Engineering 黑橙工业风：深炭灰上盖 + 亮橙中框 + 哑光黑底座 + 银旋钮
//   cyber - 极客薄荷青风：哑光黑上盖 + 荧光薄荷青中框 + 钛灰底座 + 黑旋钮
color_theme = "braun"; // [braun, te, cyber]

show_hardware_preview = true;
keycap_style = "clear_2layer"; // [clear_2layer, solid_xda]
dock_mic_lift = 0; // [0:1:25]
explode_gap = 0; // [0:1:25]
knob_cap_h = 10.0; // [8.6:0.5:16.0]
$fn = 64;


// ==================== 2. 机身黄金比例 (104 x 96 mm，7° 悬浮倾角) ====================
case_w = 104.0;         // 机身总宽 X (mm)
case_d = 96.0;          // 机身总深 Y (mm)
corner_r = 9.0;         // 更优雅流畅的 R9 大圆角 (mm)
wall_t = 2.4;
top_deck_t = 2.4;
top_skirt_h = 6.2;      // 压薄上盖围边，视觉更轻盈修长
ring_h = 2.4;           // 独立撞色中框高度 (mm)
bottom_t = 2.2;
tilt_deg = 7.0;
front_tray_h = 9.2;     // 底壳前端高度 (mm)

top_chamfer = 2.0;      // 顶面 2.0 mm 优雅 45° 大倒角
bot_undercut = 3.2;     // 底部 3.2 mm 45° 内收悬浮切角 (产生高级悬浮阴影且 0 支撑)


// ==================== 3. 硬件与磁吸充电触点参数 ====================
// --- 2x4 静音机械轴 ---
key_cols = 4;
key_rows = 2;
key_pitch = 19.05;
switch_cutout = 14.0;
plate_local_t = 1.5;
key_grid_y = -18.5;

// --- 顶部仪表盘功能区 ---
func_row_y = 24.0;

// --- 左侧：0.96 寸 OLED 屏 (实测 PCB 27.0 x 26.6 mm) ---
oled_x = -33.0;
oled_win_w = 23.8;
oled_win_h = 13.2;
oled_pcb_w = 27.0;
oled_pcb_h = 26.6;

// --- 中间：独立迷你无线麦 磁吸充电卡槽 ---
dock_x = 1.0;
mic_box_w = 29.0;
mic_box_d = 25.2;
mic_box_h = 13.4;
mic_box_r = 5.5;
dock_gap = 0.4;
dock_depth = 5.4;
pogo_slot_w = 14.6;     // 【实测更新】2P 磁吸 Pogo Pin 宽 (实测 14.3mm + 0.3mm 间隙)
pogo_slot_d = 8.2;      // 【实测更新】2P 磁吸 Pogo Pin 厚 (实测 7.9mm + 0.3mm 间隙)

// --- 右侧：EC11 + Ø22.2 mm 铝合金旋钮 ---
knob_x = 34.0;
ec11_hole_d = 7.3;
knob_cap_d = 22.2;

// --- 后方 Type-C 与独立电源开关 ---
usb_w = 9.4;
usb_h = 4.0;

// --- 底部隐藏式 M3 螺丝与防滑垫 ---
screw_inset_x = 7.2;
screw_inset_y = 7.2;
m3_boss_od = 6.0;
m3_boss_id = 2.7;
m3_through_d = 3.5;

pad_d = 8.4;
pad_depth = 0.5;
pad_inset = 15.0;


// ==================== 4. 派生参数与主题色 ====================
eps = 0.02;
inner_w = case_w - 2 * wall_t;
inner_d = case_d - 2 * wall_t;
top_total_h = top_deck_t + top_skirt_h;
tray_center_h = front_tray_h + (case_d / 2) * tan(tilt_deg);

dock_cut_w = mic_box_w + 2 * dock_gap;
dock_cut_d = mic_box_d + 2 * dock_gap;
dock_cut_r = mic_box_r + dock_gap;

// 配色方案函数
function c_top()    = (color_theme == "braun") ? "#efeae0" : (color_theme == "cyber" ? "#1e2024" : "#282a2f");
function c_ring()   = (color_theme == "braun") ? "#d86828" : (color_theme == "cyber" ? "#2dd4bf" : "#f05a28");
function c_base()   = (color_theme == "braun") ? "#c8c2b6" : (color_theme == "cyber" ? "#3b3f47" : "#18191d");
function c_key()    = (color_theme == "braun") ? "#f4f0e6" : (color_theme == "cyber" ? "#2c2f36" : "#383b42");
function c_key_hi() = c_ring();
function c_knob()   = (color_theme == "cyber") ? "#25272c" : "#d0d4dc";


// ==================== 5. 基础几何模块 ====================
module rounded_box(w, d, h, r) {
    r_safe = min(r, w / 2 - 0.01, d / 2 - 0.01);
    hull() {
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (w / 2 - r_safe), sy * (d / 2 - r_safe), 0])
                cylinder(r = r_safe, h = h);
        }
    }
}

module chamfered_box(w, d, h, r, ch_bot = 0, ch_top = 0) {
    hull() {
        if (ch_bot > 0) {
            rounded_box(w - 2 * ch_bot, d - 2 * ch_bot, 0.02, max(0.5, r - ch_bot));
            translate([0, 0, ch_bot]) rounded_box(w, d, 0.02, r);
        } else {
            rounded_box(w, d, 0.02, r);
        }
        if (ch_top > 0) {
            translate([0, 0, h - ch_top]) rounded_box(w, d, 0.02, r);
            translate([0, 0, h - 0.02])
                rounded_box(w - 2 * ch_top, d - 2 * ch_top, 0.02, max(0.5, r - ch_top));
        } else {
            translate([0, 0, h - 0.02]) rounded_box(w, d, 0.02, r);
        }
    }
}


// ==================== 6. 核心四件 Module (全部 100% 0 支撑) ====================

// 组件 1：上盖原始坐标系 (Z = 0 为与撞色中框结合面，Z = top_total_h 为外顶面)
module top_case_raw() {
    z_deck_bot = top_skirt_h;
    z_deck_top = top_total_h;

    difference() {
        // 1) 轻盈大倒角上盖主体
        chamfered_box(case_w, case_d, top_total_h, corner_r, ch_bot = 0, ch_top = top_chamfer);

        // 挖空内腔
        translate([0, 0, -eps])
            rounded_box(inner_w, inner_d, z_deck_bot + eps, max(0.5, corner_r - wall_t));

        // (顶面保持 100% 齐平贴床打印：零底面悬空桥接、零支撑、外表面哑光质感最平整！)

        // --- A) 2 x 4 静音机械轴卡口 ---
        for (c = [0 : key_cols - 1], r = [0 : key_rows - 1]) {
            kx = (c - (key_cols - 1) / 2) * key_pitch;
            ky = key_grid_y + (r - (key_rows - 1) / 2) * key_pitch;
            translate([kx - switch_cutout / 2, ky - switch_cutout / 2, z_deck_bot - eps])
                cube([switch_cutout, switch_cutout, top_deck_t + 2 * eps]);
            if (top_deck_t - 0.5 > plate_local_t) {
                translate([kx - (switch_cutout + 2.8) / 2, ky - (switch_cutout + 2.8) / 2, z_deck_bot - eps])
                    cube([switch_cutout + 2.8, switch_cutout + 2.8, (top_deck_t - 0.5 - plate_local_t) + eps]);
            }
        }

        // --- B) 左侧 0.96 寸 OLED 视窗 (带 45° 优雅内斜框) ---
        translate([oled_x - oled_win_w / 2, func_row_y - oled_win_h / 2, z_deck_bot - eps])
            cube([oled_win_w, oled_win_h, top_deck_t + 2 * eps]);
        hull() {
            translate([oled_x - oled_win_w / 2, func_row_y - oled_win_h / 2, z_deck_top - 1.0])
                cube([oled_win_w, oled_win_h, 0.02]);
            translate([oled_x - (oled_win_w + 1.2) / 2, func_row_y - (oled_win_h + 1.2) / 2, z_deck_top - 0.4])
                cube([oled_win_w + 1.2, oled_win_h + 1.2, 0.02]);
        }

        // --- C) 中间：独立迷你无线麦 贯穿卡槽 + 45° 导引倒角 + 拇指抠槽 ---
        translate([dock_x, func_row_y, z_deck_bot - eps])
            rounded_box(dock_cut_w, dock_cut_d, top_deck_t + 2 * eps, dock_cut_r);
        hull() {
            translate([dock_x, func_row_y, z_deck_top - 1.1])
                rounded_box(dock_cut_w, dock_cut_d, 0.02, dock_cut_r);
            translate([dock_x, func_row_y, z_deck_top - 0.4])
                rounded_box(dock_cut_w + 1.4, dock_cut_d + 1.4, 0.02, dock_cut_r + 0.7);
        }
        // 前侧半圆拇指抠槽
        translate([dock_x, func_row_y - dock_cut_d / 2, z_deck_bot - eps])
            cylinder(d = 8.8, h = top_deck_t + 2 * eps);

        // --- D) 右侧 EC11 编码器孔 ---
        translate([knob_x, func_row_y, z_deck_bot - eps])
            cylinder(d = ec11_hole_d, h = top_deck_t + 2 * eps);
    }

    // 下伸定位止口：上半段 (0..z_deck_bot) 与外侧壁 100% 实心融合零细缝，下半段伸出 (-(ring_h+1.8)..0) 缩 0.25mm 顺滑卡入中框与底壳！
    translate([0, 0, -eps])
        difference() {
            rounded_box(inner_w + 0.4, inner_d + 0.4, z_deck_bot + 2 * eps, max(0.5, corner_r - wall_t + 0.2));
            translate([0, 0, -eps])
                rounded_box(inner_w - 2.9, inner_d - 2.9, z_deck_bot + 4 * eps, max(0.5, corner_r - wall_t - 1.45));
        }
    translate([0, 0, -(ring_h + 1.8)])
        difference() {
            rounded_box(inner_w - 0.5, inner_d - 0.5, ring_h + 1.8 + 0.4, max(0.5, corner_r - wall_t - 0.25));
            translate([0, 0, -eps])
                rounded_box(inner_w - 2.9, inner_d - 2.9, ring_h + 1.8 + 1.0, max(0.5, corner_r - wall_t - 1.45));
        }

    // 内侧 OLED 限位筋
    for (sx = [-1, 1], sy = [-1, 1]) {
        translate([oled_x + sx * (oled_pcb_w / 2 + 0.8) - 0.8,
                   func_row_y + sy * (oled_pcb_h / 2 - 2.0) - 2.0,
                   z_deck_bot - 2.4])
            cube([1.6, 4.0, 2.4 + eps]);
    }

    // 四角 M3 隐藏式螺丝柱 (向下穿过中框与底壳锁紧，正面零螺丝孔)
    for (sx = [-1, 1], sy = [-1, 1]) {
        bx = sx * (case_w / 2 - screw_inset_x);
        by = sy * (case_d / 2 - screw_inset_y);
        difference() {
            translate([bx, by, -ring_h]) cylinder(d = m3_boss_od, h = z_deck_bot + ring_h + eps);
            translate([bx, by, -ring_h - eps]) cylinder(d = m3_boss_id, h = z_deck_bot + ring_h - 0.8);
        }
    }
}

module top_case() {
    translate([0, 0, top_total_h])
        rotate([180, 0, 0])
            top_case_raw();
}


// 组件 2：accent_ring() —— 独立撞色中框 (单独用亮橙/薄荷青 PLA 打印，0 支撑，10 分钟搞定！)
module accent_ring() {
    // 略微内缩 0.3 mm 形成精致的上下双阴影微缝，视觉极有质感
    difference() {
        rounded_box(case_w - 0.6, case_d - 0.6, ring_h, corner_r - 0.3);
        translate([0, 0, -eps])
            rounded_box(inner_w + 0.2, inner_d + 0.2, ring_h + 2 * eps, max(0.5, corner_r - wall_t + 0.1));
    }
}


// 组件 3：dock_cup() —— 2P 磁吸充电麦槽托杯 (0 支撑)
module dock_cup() {
    cup_floor_t = 2.0;
    cup_wall = 1.8;
    cup_inner_h = dock_depth - (top_deck_t - 0.45);
    flange_w = dock_cut_w + 2 * (cup_wall + 2.2);
    flange_d = dock_cut_d + 2 * (cup_wall + 2.2);

    difference() {
        union() {
            rounded_box(dock_cut_w + 2 * cup_wall, dock_cut_d + 2 * cup_wall,
                        cup_floor_t + cup_inner_h, dock_cut_r + cup_wall);
            // 45° 斜撑托缘：0 悬空 0 支撑直接平放打印！
            hull() {
                translate([0, 0, cup_floor_t + cup_inner_h - 3.6])
                    rounded_box(dock_cut_w + 2 * cup_wall, dock_cut_d + 2 * cup_wall, 0.02, dock_cut_r + cup_wall);
                translate([0, 0, cup_floor_t + cup_inner_h - 1.4])
                    rounded_box(flange_w, flange_d, 1.4, dock_cut_r + cup_wall + 2.0);
            }
        }
        translate([0, 0, cup_floor_t])
            rounded_box(dock_cut_w, dock_cut_d, cup_inner_h + 1.0, dock_cut_r);
        translate([0, 0, -eps])
            rounded_box(pogo_slot_w, pogo_slot_d, cup_floor_t + 2 * eps, 1.5);
    }
}


// 组件 4：bottom_tray() —— 7° 悬浮内收底座 (底部 3.2 mm 45° 内收阴影 + 侧边精雕竖纹，0 支撑！)
module bottom_tray() {
    difference() {
        // 1) 底部 3.2 mm 45° 大角度内收悬浮机身
        chamfered_box(case_w, case_d, 42.0, corner_r, ch_bot = bot_undercut, ch_top = 0);

        // 2) 切出精准 7° 斜面分型面
        translate([0, 0, tray_center_h])
            rotate([tilt_deg, 0, 0])
                translate([-case_w, -case_d, 0])
                    cube([case_w * 2, case_d * 2, 42.0]);

        // 3) 挖空主内腔
        translate([0, 0, bottom_t])
            rounded_box(inner_w, inner_d, 42.0, max(0.5, corner_r - wall_t));

        // 4) 美学细节：左右两侧精雕细竖纹饰条 (3 条 0.5 mm 浅竖槽，增强金属/机械质感，0 支撑)
        for (sx = [-1, 1], gy = [-24, -18, -12]) {
            translate([sx * (case_w / 2 + 0.1), gy, bot_undercut + 1.2])
                rotate([0, 0, 0])
                    translate([-0.5, -0.7, 0])
                        cube([1.0, 1.4, 30.0]);
        }

        // 5) 正后方 (+Y) 中央 Type-C 充电口 (一根线同充键盘 + 槽内迷你麦)
        usb_z = bottom_t + 4.8;
        hull() {
            for (sx = [-1, 1], sz = [-1, 1]) {
                translate([sx * (usb_w / 2 - 0.6), inner_d / 2 - 1.0, usb_z + sz * (usb_h / 2 - 0.6)])
                    rotate([-90, 0, 0]) cylinder(r = 0.6, h = wall_t + 2.0);
            }
        }

        // 6) 正后方右侧：键盘独立电源拨动开关开孔
        translate([22.0, inner_d / 2 - 1.0, bottom_t + 4.2])
            cube([6.4, wall_t + 2.0, 2.8]);

        // 7) 底面 4 颗 M3 沉头螺丝过孔
        for (sx = [-1, 1], sy = [-1, 1]) {
            bx = sx * (case_w / 2 - screw_inset_x);
            by = sy * (case_d / 2 - screw_inset_y);
            translate([bx, by, -eps]) cylinder(d = m3_through_d, h = 32.0);
            translate([bx, by, -eps]) cylinder(d1 = 6.2, d2 = m3_through_d, h = 1.6 + eps);
        }

        // 8) 底面 4 个 Ø8 mm 硅胶防滑垫沉坑
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (case_w / 2 - pad_inset), sy * (case_d / 2 - pad_inset), -eps])
                cylinder(d = pad_d, h = pad_depth + eps);
        }
    }

    // 内部四角螺丝支撑柱
    difference() {
        union() {
            for (sx = [-1, 1], sy = [-1, 1]) {
                bx = sx * (case_w / 2 - screw_inset_x);
                by = sy * (case_d / 2 - screw_inset_y);
                translate([bx, by, bottom_t - eps])
                    cylinder(d = m3_boss_od + 0.6, h = 32.0);
            }
        }
        translate([0, 0, tray_center_h])
            rotate([tilt_deg, 0, 0])
                translate([-case_w, -case_d, 0])
                    cube([case_w * 2, case_d * 2, 42.0]);
        for (sx = [-1, 1], sy = [-1, 1]) {
            bx = sx * (case_w / 2 - screw_inset_x);
            by = sy * (case_d / 2 - screw_inset_y);
            translate([bx, by, -eps]) cylinder(d = m3_through_d, h = 35.0);
        }
    }
}


// ==================== 7. 成品外观、2P 触点与迷你麦预览 ====================
module pogo_2p_preview(is_male = true) {
    color("#18181b") rounded_box(pogo_slot_w - 0.2, pogo_slot_d - 0.2, 2.2, 1.4);
    color("#cfd4dc")
        for (sx = [-1, 1]) translate([sx * 4.2, 0, is_male ? 2.1 : -0.1]) cylinder(d = 2.6, h = 0.4);
    color("#f5c542")
        for (sx = [-1, 1]) translate([sx * 1.27, 0, is_male ? 2.1 : -0.15]) cylinder(d = 1.1, h = is_male ? 1.1 : 0.4);
}

module mini_wireless_mic_preview() {
    difference() {
        color(c_top())
            chamfered_box(mic_box_w, mic_box_d, mic_box_h, mic_box_r, ch_bot = 1.2, ch_top = 1.2);
        translate([0, 0, mic_box_h - 1.5]) cylinder(d = 1.6, h = 2.0);
        for (a = [0 : 60 : 300]) {
            translate([2.1 * cos(a), 2.1 * sin(a), mic_box_h - 1.5]) cylinder(d = 1.2, h = 2.0);
        }
        translate([0, 0, mic_box_h - 0.35]) {
            difference() {
                cylinder(d = 15.6, h = 0.5);
                translate([0, 0, -eps]) cylinder(d = 14.2, h = 0.7);
            }
        }
    }
    // 与宏键盘中框同色系的撞色微腰线，视觉高度统一！
    color(c_ring())
        translate([0, 0, mic_box_h / 2 - 0.4])
            difference() {
                rounded_box(mic_box_w + 0.14, mic_box_d + 0.14, 0.8, mic_box_r + 0.07);
                translate([0, 0, -eps]) rounded_box(mic_box_w - 0.8, mic_box_d - 0.8, 1.0, mic_box_r - 0.4);
            }
    translate([0, 0, 0.1]) pogo_2p_preview(is_male = false);
}

// ==================== 7B. 定制 1U 键帽 8 款 Vibe Coding 图案预览 ====================
module keycap_icon_2d_star(r_star = 3.4) {
    difference() {
        square([r_star * 2, r_star * 2], center = true);
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * r_star, sy * r_star])
                circle(r = r_star * 0.96, $fn = 36);
        }
    }
}

module keycap_legend(idx) {
    ink = (color_theme == "braun") ? "#222428" : "#f4f0e6";
    accent = c_ring();

    if (idx == 0) {
        // 01: 语音麦克风 + 声波 (暖白印在焦糖橙主按键上)
        color("#f4f0e6")
        linear_extrude(0.18) {
            // 麦克风胶囊外框
            difference() {
                hull() {
                    translate([0, 1.8]) circle(r = 1.35, $fn = 24);
                    translate([0, -0.3]) circle(r = 1.35, $fn = 24);
                }
                hull() {
                    translate([0, 1.8]) circle(r = 0.85, $fn = 24);
                    translate([0, -0.3]) circle(r = 0.85, $fn = 24);
                }
            }
            // 胶囊横杠
            translate([0, 0.9]) square([2.2, 0.45], center = true);
            // U 型托架
            difference() {
                translate([0, -0.2]) circle(r = 2.25, $fn = 32);
                translate([0, -0.2]) circle(r = 1.75, $fn = 32);
                translate([0, 1.4]) square([5.2, 3.2], center = true);
            }
            // 底座支架
            translate([0, -2.75]) square([0.5, 1.1], center = true);
            translate([0, -3.25]) square([2.6, 0.5], center = true);
            // 左右对称声波条
            for (sx = [-1, 1]) {
                translate([sx * 3.1, 0.4])
                    hull() {
                        translate([0, 1.0]) circle(r = 0.28, $fn = 16);
                        translate([0, -1.0]) circle(r = 0.28, $fn = 16);
                    }
                translate([sx * 3.9, 0.4])
                    hull() {
                        translate([0, 0.5]) circle(r = 0.25, $fn = 16);
                        translate([0, -0.5]) circle(r = 0.25, $fn = 16);
                    }
            }
        }
    } else if (idx == 1) {
        // 02: Google Gemini 四角星
        color("#4b7df3")
        linear_extrude(0.18)
            keycap_icon_2d_star(3.6);
    } else if (idx == 2) {
        // 03: Claude 珊瑚橙星芒
        color("#d97757")
        linear_extrude(0.18) {
            circle(r = 1.3, $fn = 28);
            for (i = [0 : 11]) {
                ray_len = (i % 2 == 0) ? 3.5 : 2.85;
                rotate([0, 0, i * 30])
                    hull() {
                        circle(r = 0.34, $fn = 16);
                        translate([ray_len, 0]) circle(r = 0.26, $fn = 16);
                    }
            }
        }
    } else if (idx == 3) {
        // 04: OpenAI 六边花结
        color(ink)
        linear_extrude(0.18) {
            for (a = [0 : 60 : 300]) {
                rotate([0, 0, a])
                    translate([0.95, 1.6])
                        difference() {
                            hull() {
                                translate([-0.9, 0]) circle(r = 1.25, $fn = 24);
                                translate([0.9, 0]) circle(r = 1.25, $fn = 24);
                            }
                            hull() {
                                translate([-0.9, 0]) circle(r = 0.78, $fn = 24);
                                translate([0.9, 0]) circle(r = 0.78, $fn = 24);
                            }
                        }
            }
        }
    } else if (idx == 4) {
        // 05: Cursor 立体几何六边光标
        r_hex = 3.55;
        dx = r_hex * cos(30);
        dy = r_hex * sin(30);
        // 暗面 (左下)
        color("#222428")
        linear_extrude(0.18)
            polygon([[0, 0], [-dx, dy], [-dx, -dy], [0, -r_hex]]);
        // 中灰面 (顶部 + 右下)
        color("#6e727a")
        linear_extrude(0.18) {
            polygon([[0, 0], [0, r_hex], [-dx, dy]]);
            polygon([[0, 0], [dx, dy], [0, r_hex]]);
            polygon([[0, 0], [dx, -dy], [0, -r_hex]]);
        }
        // 亮色光标三角面 (右侧)
        color("#e5e8ef")
        linear_extrude(0.20)
            polygon([[0, 0], [dx, dy], [dx * 0.42, -dy * 0.42]]);
    } else if (idx == 5) {
        // 06: Vibe Coding 终端 >_ + 橙色星芒
        color(ink)
        linear_extrude(0.18) {
            // 符号 >
            translate([-2.0, 0.2]) {
                rotate([0, 0, -45]) translate([0, 0.95]) square([0.9, 2.7], center = true);
                rotate([0, 0, 45])  translate([0, -0.95]) square([0.9, 2.7], center = true);
            }
            // 下划线 _
            translate([1.65, -1.7]) square([3.2, 0.9], center = true);
        }
        color(accent)
        translate([1.9, 1.55, 0])
            linear_extrude(0.18)
                keycap_icon_2d_star(1.15);
    } else if (idx == 6) {
        // 07: Git 分支提交
        color(ink)
        linear_extrude(0.18) {
            translate([-1.3, 0]) square([0.85, 5.2], center = true);
            translate([-1.3, 2.7]) circle(r = 1.05, $fn = 24);
            translate([-1.3, -2.7]) circle(r = 1.05, $fn = 24);
            // 弯折分支臂
            hull() {
                translate([-1.3, -1.4]) circle(r = 0.42, $fn = 16);
                translate([0.1, -0.2]) circle(r = 0.42, $fn = 16);
            }
            hull() {
                translate([0.1, -0.2]) circle(r = 0.42, $fn = 16);
                translate([1.6, 0.2]) circle(r = 0.42, $fn = 16);
            }
        }
        color(accent)
        linear_extrude(0.20)
            translate([1.85, 0.25]) circle(r = 1.05, $fn = 24);
    } else if (idx == 7) {
        // 08: 博朗风 Enter 发送 (⏎) + 橙色圆点
        color(ink)
        linear_extrude(0.18) {
            // 右侧竖杆
            translate([2.35, 0.55]) square([0.95, 4.1], center = true);
            // 底部横杆
            translate([0.55, -1.05]) square([4.5, 0.95], center = true);
            // 左侧实心三角箭头
            polygon([[-3.1, -1.05], [-0.9, 0.75], [-0.9, -2.85]]);
        }
        color(accent)
        linear_extrude(0.20)
            translate([-0.1, 0.75]) circle(r = 0.78, $fn = 24);
    }
}

module console_hardware_preview() {
    // 1) 8 颗定制 1U 键帽 (第一排 r=1: 麦/Gemini/Claude/OpenAI；第二排 r=0: Cursor/>_/Git/Enter)
    // 支持在右侧定制面板切换: clear_2layer (透明水晶双层可插纸键帽) / solid_xda (实色热升华键帽)
    for (c = [0 : key_cols - 1], r = [0 : key_rows - 1]) {
        kx = (c - (key_cols - 1) / 2) * key_pitch;
        ky = key_grid_y + (r - (key_rows - 1) / 2) * key_pitch;
        key_idx = (r == 1) ? c : (4 + c);
        is_hero = (key_idx == 0);

        if (keycap_style == "clear_2layer") {
            // 1A) 双层键帽内部白色底座 + 居中方形印刷贴纸卡
            color("#ebe7de")
                translate([kx, ky, top_total_h + 1.0])
                    chamfered_box(14.4, 14.4, 6.1, 1.6, ch_bot = 0, ch_top = 0.6);
            color(is_hero ? c_key_hi() : c_key())
                translate([kx, ky, top_total_h + 1.0 + 6.1])
                    rounded_box(13.2, 13.2, 0.25, 0.7);
            translate([kx, ky, top_total_h + 1.0 + 6.33])
                scale([0.84, 0.84, 1.0])
                    keycap_legend(key_idx);
        } else {
            // 1B) 传统实色 XDA 键帽
            color(is_hero ? c_key_hi() : c_key())
                translate([kx, ky, top_total_h + 1.0])
                    chamfered_box(17.8, 17.8, 7.6, 2.2, ch_bot = 0, ch_top = 1.5);
            translate([kx, ky, top_total_h + 1.0 + 7.58])
                keycap_legend(key_idx);
        }
    }

    // 2) 0.96 寸 OLED 屏幕点亮真实 UI 预览 (玻璃黑底 + 模式文字 + 实时音频电平条 + 电量图标)
    color("#0a0d10")
        translate([oled_x - oled_win_w / 2, func_row_y - oled_win_h / 2, top_total_h - 1.5])
            cube([oled_win_w, oled_win_h, 0.85]);
    // 顶部模式文字 "VIBE AI"
    color("#e8f4f8")
        translate([oled_x - 10.2, func_row_y + 1.8, top_total_h - 0.62])
            linear_extrude(0.12)
                text("VIBE AI", size = 2.9, font = "Liberation Sans:style=Bold");
    // 右上角小电池图标
    color("#e8f4f8")
        translate([oled_x + 6.5, func_row_y + 2.1, top_total_h - 0.62]) {
            cube([3.8, 2.0, 0.12]);
            translate([3.8, 0.45, 0]) cube([0.5, 1.1, 0.12]);
        }
    // 下半区 7 根实时麦克风音频律动柱
    bar_heights = [2.0, 4.2, 5.4, 3.5, 5.0, 2.8, 1.8];
    color(c_ring())
        for (bi = [0 : 6]) {
            translate([oled_x - 9.8 + bi * 2.9, func_row_y - 5.2, top_total_h - 0.62])
                cube([1.8, bar_heights[bi], 0.12]);
        }

    // 3) 矮款黑色 CD 纹亮银倒角铝合金旋钮 (实购 Ø20 x 10 mm，与迷你麦和键帽高度齐平，无一字标)
    color("#1f2126")
        translate([knob_x, func_row_y, top_total_h - 0.3])
            cylinder(d = knob_cap_d, h = knob_cap_h - 0.7);
    // 顶部亮银 CNC 倒角边环
    color("#dce0e8")
        translate([knob_x, func_row_y, top_total_h - 0.3 + knob_cap_h - 0.7])
            cylinder(d1 = knob_cap_d, d2 = knob_cap_d - 1.2, h = 0.7);
    // 顶部深黑 CD 放射纹圆面
    color("#16181c")
        translate([knob_x, func_row_y, top_total_h - 0.3 + knob_cap_h - 0.05])
            cylinder(d = knob_cap_d - 1.4, h = 0.08);

    // 4) 槽底 2P 金色磁吸公头触点
    translate([dock_x, func_row_y, top_total_h - 0.45 - dock_depth - 2.0])
        pogo_2p_preview(is_male = true);

    // 5) 顶部中央可拔插独立迷你无线麦
    translate([dock_x, func_row_y, top_total_h - 0.45 - dock_depth + dock_mic_lift])
        mini_wireless_mic_preview();

    // 6) 最后绘制透明亚克力外罩 (OpenSCAD 半透明件必须后渲染，才能清晰透视内部贴图)
    if (keycap_style == "clear_2layer") {
        for (c = [0 : key_cols - 1], r = [0 : key_rows - 1]) {
            kx = (c - (key_cols - 1) / 2) * key_pitch;
            ky = key_grid_y + (r - (key_rows - 1) / 2) * key_pitch;
            color([0.90, 0.96, 1.0, 0.30])
                translate([kx, ky, top_total_h + 1.0])
                    hull() {
                        rounded_box(17.8, 17.8, 0.4, 2.0);
                        translate([0, 0, 7.2]) rounded_box(15.6, 15.6, 0.4, 1.6);
                        translate([0, 0, 7.6]) rounded_box(14.8, 14.8, 0.2, 1.4);
                    }
        }
    }
}


// ==================== 8. 渲染分发控制 ====================
if (show_which == "top_case") {
    top_case();
} else if (show_which == "accent_ring") {
    accent_ring();
} else if (show_which == "bottom_tray") {
    bottom_tray();
} else if (show_which == "dock_cup") {
    dock_cup();
} else if (show_which == "assembled") {
    // 1) 悬浮内收底壳
    color(c_base())
        bottom_tray();

    // 2) 独立三明治撞色中框 + 轻盈大倒角上盖 (同法线对齐，零错位)
    translate([0, 0, tray_center_h])
        rotate([tilt_deg, 0, 0]) {
            translate([0, 0, explode_gap * 0.5])
                color(c_ring())
                    accent_ring();

            translate([0, 0, ring_h + explode_gap]) {
                color(c_top())
                    top_case_raw();
                translate([dock_x, func_row_y, top_total_h - 0.45 - dock_depth - 2.0])
                    color("#2d2f35") dock_cup();
                if (show_hardware_preview)
                    console_hardware_preview();
            }
        }
}
