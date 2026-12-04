// ============================================================================
// ESP32-S3-Zero 超迷你 USB 麦克风外壳 + 体积直观对照 (OpenSCAD)
// 亮点：
//   - 适配 Waveshare ESP32-S3-Zero (23.5 x 18 mm 邮票板，不焊排针直接焊细线) + INMP441
//   - 外尺寸仅 29.0 x 24.0 x 13.4 mm —— 体积不到 N16R8 版的 1/5 (缩小 82%)！
//   - 类似 DJI Mic / 领夹麦风格：R5.5 圆润胶囊 + 45° 立体倒角 + 环绕腰线 + 同心点阵麦网
//   - 默认 "compare" 模式：按 F5 即可同屏对比【原 N16R8 外壳】【新 S3-Zero 迷你麦】【1元硬币】
//   - 三件 (base / lid / mic_holder) 全部 100% 零支撑打印
// ============================================================================

// ==================== 1. 渲染模式切换 ====================
// 可选值:
//   "desk_setup" - 【推荐先看】S3-Zero 迷你麦 + 45° 桌面倾斜底座 完整桌面形态 (+ 右侧1元硬币参照)
//   "compare"    - 同屏尺寸对照：左=原N16R8外壳，中=新S3-Zero迷你麦，右=1元硬币(Ø25mm)
//   "assembled"  - 仅看 S3-Zero 迷你麦整机装配 (可调 explode_gap 展开看内部)
//   "base"       - 底壳 (导出 base.stl，0 支撑)
//   "lid"        - 上盖 (翻转贴床，导出 lid.stl，0 支撑)
//   "mic_holder" - 咪头支架 (导出 mic_holder.stl，0 支撑)
//   "stand"      - 45° 桌面倾斜配重底座 (导出 stand.stl，0 支撑)
show_which = "desk_setup";

show_hardware_preview = true; // 是否显示内部 S3-Zero + INMP441 半透明参考模型
explode_gap = 0;              // 爆炸展开高度 (仅 assembled / compare 模式有效)
$fn = 64;


// ==================== 2. 【实测必改】S3-Zero 与 INMP441 硬件参数 ====================
pcb_l = 23.5;           // ESP32-S3-Zero 板长 (mm)
pcb_w = 18.0;           // ESP32-S3-Zero 板宽 (mm)
pcb_t = 1.2;            // ESP32-S3-Zero 板厚 (mm)
usb_z_from_pcb_top = 1.6; // Type-C 开口中心高出 PCB 上表面距离 (mm)
usb_w = 9.0;            // Type-C 开孔基础宽 (mm)
usb_h = 3.5;            // Type-C 开孔基础高 (mm)
usb_tol = 0.3;          // 开孔容错 (mm)

mic_dia = 14.0;         // INMP441 直径 (mm)
mic_t = 1.0;            // INMP441 板厚 (mm)
mic_chip_h = 1.0;       // INMP441 背面芯片高度 (mm)


// ==================== 3. 超迷你机身尺寸参数 (外尺寸 29.0 x 25.2 x 13.4 mm) ====================
inner_l = 25.4;         // 内腔长 (mm，23.5 板 + 前后限位余量)
inner_w = 21.6;         // 内腔宽 (mm，适配 18.0 板 + 咪头支架与止口避让)
inner_h = 10.0;         // 内腔高 (mm，1.0板下 + 1.2板 + 3.2Type-C + 2.6走线 + 2.0咪头)
wall_t = 1.8;           // 侧壁厚 (mm)
bottom_t = 1.6;         // 底板厚 (mm)
lid_t = 1.8;            // 上盖厚 (mm)
corner_r = 5.5;         // 四角大圆角 (mm)

top_chamfer = 1.2;      // 顶边 45° 斜切倒角 (mm)
bot_chamfer = 1.2;      // 底边 45° 斜切倒角 (mm)
waist_groove_w = 0.8;   // 分型腰线宽 (mm)
waist_groove_d = 0.5;   // 分型腰线深 (mm)

under_board_h = 1.0;    // 板下走线/焊点避让高度 (mm)
usb_wall_gap = 0.3;     // Type-C 端贴壁间隙 (mm)
pcb_fit_gap = 0.25;     // 主板限位单边间隙 (mm)

// 止口与无螺丝卡扣定位 (迷你体积取消螺丝柱，靠弹性止口+微卡点紧配)
lid_gap_total = 0.3;    // 止口总装配间隙 (单边 0.15 mm，略紧阻尼感，盖上不掉)
lip_t = 1.0;            // 止口凸缘厚 (mm)
lip_h = 1.8;            // 止口凸缘深 (mm)

// 顶部居中麦克风网罩 (7孔点阵 + 外圈同心装饰细环，纯平内凹 0 支撑)
mic_grille_pattern = "ring"; // "ring" = 7孔网罩；"single" = 单 Ø2.5 mm 孔
mic_hole_d = 2.5;
mic_grille_center_d = 1.6;
mic_grille_hole_d = 1.2;
mic_grille_ring_r = 2.1;
mic_recess_d = 6.6;
mic_recess_depth = 0.3;
mic_accent_id = 14.2;
mic_accent_od = 15.6;
mic_accent_depth = 0.35;

// 咪头支架参数
mic_holder_cavity = 0.8;
mic_holder_back_t = 1.0;
mic_holder_wall_t = 1.0;
mic_collar_h = 0.7;
mic_wire_slot_w = 9.0;

// 底部微型硅胶垫沉坑 (适配 Ø4 mm 硅胶垫，0 支撑)
foot_pad_d = 4.2;
foot_pad_depth = 0.4;
foot_inset_x = 6.5;
foot_inset_y = 5.5;

// --- 45° 桌面倾斜配重底座参数 (适合固定坐着打游戏/写代码/开会) ---
stand_angle = 45;           // 仰角 (°)，正对坐姿嘴部方向
stand_base_l = 44.0;        // 底座长度 (mm，后端加长防插线后仰)
stand_base_w = 34.0;        // 底座宽度 (mm)
stand_base_h = 6.5;         // 底座基础高度 (mm)
stand_cradle_gap = 0.4;     // 麦克风滑入卡槽的单边间隙 (mm，方便随时拿起/放回)
stand_coin_d = 25.8;        // 底部配重槽直径 (mm，适配 1~2 枚 1 元硬币配重防线拖拽)
stand_coin_depth = 3.8;     // 底部配重槽深度 (mm，可叠放 2 枚 1 元硬币并点胶封平)
stand_mic_z = 23.0;         // 麦克风中心在底座上的高度 (mm，总高约 3.8 cm，避开底部硬币槽)


// ==================== 4. 派生参数 ====================
eps = 0.02;
outer_l = inner_l + 2 * wall_t;     // 29.0 mm
outer_w = inner_w + 2 * wall_t;     // 24.0 mm
base_body_h = bottom_t + inner_h;   // 11.6 mm
total_h_case = base_body_h + lid_t; // 13.4 mm

pcb_x_min = -inner_l / 2 + usb_wall_gap;
pcb_x_max = pcb_x_min + pcb_l;
lip_clearance = lid_gap_total / 2;

collar_id = mic_dia + 0.3;
collar_od = collar_id + 2 * 1.0;
holder_inner_d = mic_dia + 0.3;
holder_cavity_d = mic_dia - 2.4;
holder_cavity_total = mic_chip_h + mic_holder_cavity;
holder_skirt_id = collar_od + 0.35;
holder_od = holder_skirt_id + 2 * mic_holder_wall_t;
holder_ledge_z = mic_holder_back_t + holder_cavity_total;


// ==================== 5. 基础几何模块 ====================
module rounded_box(l, w, h, r) {
    r_safe = min(r, l / 2 - 0.01, w / 2 - 0.01);
    hull() {
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (l / 2 - r_safe), sy * (w / 2 - r_safe), 0])
                cylinder(r = r_safe, h = h);
        }
    }
}

module chamfered_box(l, w, h, r, ch_bot = 0, ch_top = 0) {
    hull() {
        if (ch_bot > 0) {
            rounded_box(l - 2 * ch_bot, w - 2 * ch_bot, 0.02, max(0.5, r - ch_bot));
            translate([0, 0, ch_bot]) rounded_box(l, w, 0.02, r);
        } else {
            rounded_box(l, w, 0.02, r);
        }
        if (ch_top > 0) {
            translate([0, 0, h - ch_top]) rounded_box(l, w, 0.02, r);
            translate([0, 0, h - 0.02])
                rounded_box(l - 2 * ch_top, w - 2 * ch_top, 0.02, max(0.5, r - ch_top));
        } else {
            translate([0, 0, h - 0.02]) rounded_box(l, w, 0.02, r);
        }
    }
}

module rounded_rect_x(len_x, w_y, h_z, r) {
    r_safe = min(r, w_y / 2 - 0.01, h_z / 2 - 0.01);
    hull() {
        for (sy = [-1, 1], sz = [-1, 1]) {
            translate([0, sy * (w_y / 2 - r_safe), sz * (h_z / 2 - r_safe)])
                rotate([0, 90, 0]) cylinder(r = r_safe, h = len_x);
        }
    }
}

module rounded_chamfer_x(depth, w_y, h_z, r, chamfer) {
    r_safe = min(r, w_y / 2 - 0.01, h_z / 2 - 0.01);
    hull() {
        for (sy = [-1, 1], sz = [-1, 1]) {
            translate([0, sy * (w_y / 2 - r_safe), sz * (h_z / 2 - r_safe)])
                rotate([0, 90, 0]) cylinder(r1 = r_safe + chamfer, r2 = r_safe, h = depth);
        }
    }
}

module waist_groove_cutter(h, depth) {
    difference() {
        rounded_box(outer_l + 2.0, outer_w + 2.0, h, corner_r + 1.0);
        translate([0, 0, -eps])
            rounded_box(outer_l - 2 * depth, outer_w - 2 * depth,
                        h + 2 * eps, max(0.5, corner_r - depth));
    }
}


// ==================== 6. 核心三件 Module ====================
module base() {
    z_floor = bottom_t;
    z_top = base_body_h;

    difference() {
        chamfered_box(outer_l, outer_w, base_body_h, corner_r, ch_bot = bot_chamfer, ch_top = 0);

        // 底部 4 个硅胶垫沉坑
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (outer_l / 2 - foot_inset_x),
                       sy * (outer_w / 2 - foot_inset_y), -eps])
                cylinder(d = foot_pad_d, h = foot_pad_depth + eps);
        }

        // 内腔
        translate([0, 0, z_floor])
            rounded_box(inner_l, inner_w, inner_h + eps, max(0.5, corner_r - wall_t));

        // 单个居中 Type-C 开孔 + 45° 外倒角
        usb_cut_w = usb_w + usb_tol;
        usb_cut_h = usb_h + usb_tol;
        usb_z_center = z_floor + under_board_h + pcb_t + usb_z_from_pcb_top;

        translate([-outer_l / 2 - eps, 0, usb_z_center])
            rounded_rect_x(wall_t + 2 * eps, usb_cut_w, usb_cut_h, 0.6);
        translate([-outer_l / 2 - eps, 0, usb_z_center])
            rounded_chamfer_x(0.5 + eps, usb_cut_w, usb_cut_h, 0.6, 0.5 + eps);

        // 下半边腰线
        translate([0, 0, z_top - waist_groove_w / 2])
            waist_groove_cutter(waist_groove_w / 2 + eps, waist_groove_d);
    }

    // 内部主板托台与后端限位块 (托高 1 mm + 侧向卡位)
    rib_h = under_board_h + pcb_t + 1.0 + eps;
    for (sy = [-1, 1]) {
        // 两侧托台条
        translate([pcb_x_min + 2.0, sy * (pcb_w / 2 - 1.5) - 1.5, z_floor - eps])
            cube([pcb_l - 4.0, 3.0, under_board_h + eps]);
        // 后端 +X 限位挡块
        translate([pcb_x_max + pcb_fit_gap, sy * (pcb_w / 2 - 2.0) - 1.5, z_floor - eps])
            cube([1.0, 3.0, rib_h]);
        // 两侧 Y 向小挡块
        translate([-2.0, sy * (pcb_w / 2 + pcb_fit_gap + 0.5) - 0.5, z_floor - eps])
            cube([4.0, 1.0, rib_h]);
    }
}

module lid_raw() {
    difference() {
        union() {
            // 上盖主体 (带 45° 顶部斜切)
            chamfered_box(outer_l, outer_w, lid_t, corner_r, ch_bot = 0, ch_top = top_chamfer);

            // 四边紧凑止口凸缘 (分段避开圆角，紧配对位)
            rib_long = inner_l - 2 * (corner_r - wall_t + 0.8);
            rib_short = inner_w - 2 * (corner_r - wall_t + 0.8);
            ry = inner_w / 2 - lip_clearance - lip_t / 2;
            rx = inner_l / 2 - lip_clearance - lip_t / 2;

            for (sy = [-1, 1]) {
                translate([-rib_long / 2, sy * ry - lip_t / 2, -lip_h])
                    cube([rib_long, lip_t, lip_h + eps]);
            }
            for (sx = [-1, 1]) {
                translate([sx * rx - lip_t / 2, -rib_short / 2, -lip_h])
                    cube([lip_t, rib_short, lip_h + eps]);
            }

            // 上盖内侧居中：INMP441 同心定位环
            translate([0, 0, -mic_collar_h]) {
                difference() {
                    cylinder(d = collar_od, h = mic_collar_h + eps);
                    translate([0, 0, -eps]) cylinder(d = collar_id, h = mic_collar_h + 3 * eps);
                    translate([-(collar_od + 2) / 2, -mic_wire_slot_w / 2, -eps])
                        cube([collar_od + 2, mic_wire_slot_w, mic_collar_h + 3 * eps]);
                }
            }
        }

        // 顶部居中 7 孔点阵麦克风网罩
        if (mic_grille_pattern == "ring") {
            translate([0, 0, -eps]) cylinder(d = mic_grille_center_d, h = lid_t + 2 * eps);
            for (a = [0 : 60 : 300]) {
                translate([mic_grille_ring_r * cos(a), mic_grille_ring_r * sin(a), -eps])
                    cylinder(d = mic_grille_hole_d, h = lid_t + 2 * eps);
            }
        } else {
            translate([0, 0, -eps]) cylinder(d = mic_hole_d, h = lid_t + 2 * eps);
        }

        // 防尘网浅沉台 + 外圈同心装饰细环槽
        translate([0, 0, lid_t - mic_recess_depth])
            cylinder(d = mic_recess_d, h = mic_recess_depth + eps);
        translate([0, 0, lid_t - mic_accent_depth]) {
            difference() {
                cylinder(d = mic_accent_od, h = mic_accent_depth + eps);
                translate([0, 0, -eps])
                    cylinder(d = mic_accent_id, h = mic_accent_depth + 3 * eps);
            }
        }

        // 上半边腰线
        translate([0, 0, -eps])
            waist_groove_cutter(waist_groove_w / 2 + eps, waist_groove_d);
    }
}

module lid() {
    translate([0, 0, lid_t])
        rotate([180, 0, 0])
            lid_raw();
}

module mic_holder() {
    total_h = holder_ledge_z + mic_t - 0.1;
    difference() {
        cylinder(d = holder_od, h = total_h);
        translate([0, 0, mic_holder_back_t]) cylinder(d = holder_cavity_d, h = total_h);
        translate([0, 0, holder_ledge_z]) cylinder(d = holder_inner_d, h = total_h);
        collar_step_z = holder_ledge_z + max(0.1, mic_t - mic_collar_h - 0.1);
        translate([0, 0, collar_step_z]) cylinder(d = holder_skirt_id, h = total_h);
        translate([-(holder_od + 2) / 2, -mic_wire_slot_w / 2, mic_holder_back_t])
            cube([holder_od + 2, mic_wire_slot_w, total_h]);
    }
}


// ----------------------------------------------------------------------------
// 组件 4：stand() —— 45° 桌面倾斜配重底座 (0 支撑打印，Type-C 线从后上方隐蔽引出)
// ----------------------------------------------------------------------------
module stand() {
    cradle_l = outer_l + 2 * stand_cradle_gap;
    cradle_w = outer_w + 2 * stand_cradle_gap;
    cradle_wall = 2.2;
    cradle_cheek_h = 7.5; // 两侧包边高度，稳固夹持麦克风又完全不遮挡顶面麦网

    difference() {
        union() {
            // 1) 稳重倒角底座 (带 45° 底边斜切)
            chamfered_box(stand_base_l, stand_base_w, stand_base_h, 7.0, ch_bot = 1.2, ch_top = 0.8);

            // 2) 45° 倾斜承托机身 (与底座平滑融合，无 >45° 悬空)
            hull() {
                translate([0, 0, stand_base_h - 1.0])
                    rounded_box(stand_base_l - 4.0, cradle_w + 2 * cradle_wall, 1.0, 5.5);
                translate([0, 0, stand_mic_z])
                    rotate([0, stand_angle, 0])
                        translate([0, 0, -total_h_case / 2 - 2.4])
                            rounded_box(cradle_l + 2 * cradle_wall, cradle_w + 2 * cradle_wall, 2.4, 5.5);
            }

            // 3) 45° 倾斜卡槽围框 (底部前唇 + 左右护翼，后侧 -X 完全敞开让 Type-C 线直出)
            translate([0, 0, stand_mic_z])
                rotate([0, stand_angle, 0])
                    translate([0, 0, -total_h_case / 2 - 2.4])
                        rounded_box(cradle_l + 2 * cradle_wall,
                                    cradle_w + 2 * cradle_wall,
                                    2.4 + cradle_cheek_h, 5.5);
        }

        // 挖出麦克风滑入槽 (向 +Z 和 -X 方向贯通敞开，方便拿放与 Type-C 走线)
        translate([0, 0, stand_mic_z])
            rotate([0, stand_angle, 0]) {
                // 主体容纳腔
                translate([0, 0, -total_h_case / 2])
                    rounded_box(cradle_l, cradle_w, total_h_case + 10.0, corner_r + 0.3);
                // 后侧 (-X) 敞开通道，让 Type-C 插头与线材毫无遮挡向后引出
                translate([-cradle_l / 2 - 4.0, -(cradle_w - 4.0) / 2, -total_h_case / 2 + 0.2])
                    cube([8.0, cradle_w - 4.0, total_h_case + 10.0]);
            }

        // 底部硬币配重槽 (可塞 1~2 枚 1 元硬币增加稳重感，防数据线拽动)
        translate([0, 0, -eps])
            cylinder(d = stand_coin_d, h = stand_coin_depth + eps);

        // 底部 4 个硅胶减震垫沉坑 (适配 Ø5 mm 硅胶垫，隔绝敲键盘桌面震动)
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (stand_base_l / 2 - 6.5), sy * (stand_base_w / 2 - 5.5), -eps])
                cylinder(d = 5.4, h = 0.5 + eps);
        }
    }
}


// ==================== 7. 硬件预览与尺寸参照物 ====================
module hardware_preview() {
    z_pcb_bot = bottom_t + under_board_h;
    z_pcb_top = z_pcb_bot + pcb_t;
    z_lid_inner = base_body_h + explode_gap;

    // ESP32-S3-Zero 邮票板 (深蓝/深绿)
    color([0.1, 0.45, 0.75, 0.75])
        translate([pcb_x_min, -pcb_w / 2, z_pcb_bot])
            cube([pcb_l, pcb_w, pcb_t]);
    // 单个 Type-C 母座
    color([0.82, 0.82, 0.86, 0.85])
        translate([pcb_x_min - 0.6, -4.45, z_pcb_top])
            cube([7.2, 8.9, 3.2]);
    // INMP441 模块 (紫色)
    color([0.55, 0.2, 0.75, 0.8])
        translate([0, 0, z_lid_inner - mic_t])
            cylinder(d = mic_dia, h = mic_t);
}

// 参照物 1：上一版 N16R8 外壳体积轮廓 (70.5 x 34.5 x 22.2 mm)
module ghost_n16r8_case() {
    color([0.75, 0.75, 0.78, 0.32])
        chamfered_box(70.5, 34.5, 22.2, 6.0, ch_bot = 1.4, ch_top = 1.4);
}

// 参照物 2：1 元人民币硬币 (Ø25 mm x 1.85 mm)
module ref_coin_1rmb() {
    color([0.85, 0.85, 0.88, 0.9])
        cylinder(d = 25.0, h = 1.85);
}


// ==================== 8. 渲染分发控制 ====================
if (show_which == "base") {
    base();
} else if (show_which == "lid") {
    lid();
} else if (show_which == "mic_holder") {
    mic_holder();
} else if (show_which == "stand") {
    stand();
} else if (show_which == "assembled") {
    base();
    translate([0, 0, base_body_h + explode_gap]) lid_raw();
    translate([0, 0, base_body_h + explode_gap - mic_t - holder_ledge_z]) mic_holder();
    if (show_hardware_preview) hardware_preview();
} else if (show_which == "desk_setup") {
    // 45° 桌面倾斜底座 (哑光深灰)
    color("#34343a")
        stand();

    // 放入底座中的 S3-Zero 迷你麦 (哑光黑，45° 朝向你，Type-C 口朝后上方隐蔽走线)
    translate([0, 0, stand_mic_z])
        rotate([0, stand_angle, 0])
            translate([0, 0, -total_h_case / 2]) {
                color("#232327") {
                    base();
                    translate([0, 0, base_body_h + explode_gap]) lid_raw();
                }
                translate([0, 0, base_body_h + explode_gap - mic_t - holder_ledge_z]) mic_holder();
                if (show_hardware_preview) hardware_preview();
            }

    // 右侧放一枚 1 元人民币硬币作大小参照 (Ø25 mm)
    translate([42, 0, 0])
        ref_coin_1rmb();
} else if (show_which == "compare") {
    // 左：上一版 N16R8 外壳 (半透明灰，70.5 x 34.5 x 22.2 mm)
    translate([-62, 0, 0])
        ghost_n16r8_case();

    // 中：新版 ESP32-S3-Zero 超迷你麦 (深灰黑预览，29.0 x 25.2 x 13.4 mm)
    color("#2c2c30") {
        base();
        translate([0, 0, base_body_h + explode_gap]) lid_raw();
    }
    translate([0, 0, base_body_h + explode_gap - mic_t - holder_ledge_z]) mic_holder();
    if (show_hardware_preview) hardware_preview();

    // 右：1 元人民币硬币参照物 (Ø25 mm)
    translate([36, 0, 0])
        ref_coin_1rmb();
}
