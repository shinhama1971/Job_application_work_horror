# ============================================================================
# ファイルの役割: 壁のコンクリート・鉄・木・塗装の、細かい凹凸の画像（法線マップ・くぼみ・粗さ）を計算で作り、PNG に書き出している。
# 実行: python tools\generate_surface_textures.py   （numpy と Pillow を使う）
# 出力: assets\texture\surface\{concrete,metal,wood,paint}_{normal,mask}.png（1024×1024。上下左右につなぎ目なく繰り返せる）
#       引数で作る物を選べる（例: python tools\generate_surface_textures.py wood）
#
# ・normal の画像：RGB = 面に沿った座標での法線（0〜1 に詰めた値。B が上向き）、A = 高さ（0.5 が平ら）。
#   G は画像の下向き（行が増える向き）を正にしている。シェーダーは画像の v をワールドの上向きに合わせて読むので、そのまま使える。
# ・mask の画像：R = くぼみの暗さ（1 = 開けた所、小さいほど穴の奥）、G = 粗さの増減（0.5 で変えない）、
#   B = 色の濃淡（0.5 で変えない）、A = 錆の細かいまだら（鉄だけ。ほかは 0）。
# ・木は木目が画像の横（u）に流れる。塗装は、塗膜のゆず肌・剥げ・傷（ドアと天井の照明の本体）。
# ・シェーダー側は shader/surfaceTextures.hlsli。ゲームが読むのは SurfaceTextures.cpp。
# ・ノイズは周波数の空間で白色雑音を絞って作っている（FFT は周期的なので、何もしなくても端がつながる）。
#   穴や傷は、座標を画像の大きさで割った余りで描いて、端をまたいでも反対側へ続くようにしている。
# ============================================================================

import os
import sys

import numpy as np
from PIL import Image

SIZE = 1024
SEED_CONCRETE = 1971
SEED_METAL = 629
SEED_WOOD = 1104
SEED_PAINT = 2026

OUTPUT_DIRECTORY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "texture", "surface")

# 高さから法線を作るときの傾きの強さ（画像の1画素あたりの高さの差に掛ける）。大きいほど凹凸が立つ
CONCRETE_NORMAL_STRENGTH = 3.2
METAL_NORMAL_STRENGTH = 2.6
WOOD_NORMAL_STRENGTH = 3.0
PAINT_NORMAL_STRENGTH = 2.4


def frequency_grid(size):
    """FFT の各要素の周波数の大きさ（1周期あたりの波の数）"""
    f = np.fft.fftfreq(size) * size
    fx, fy = np.meshgrid(f, f)
    return fx, fy


def band_noise(rng, size, center, width, stretch=(1.0, 1.0)):
    """center 周期あたりの波を中心にした帯域のノイズ（平均0、標準偏差1）。stretch で向きごとに伸ばす"""
    fx, fy = frequency_grid(size)
    radius = np.sqrt((fx * stretch[0]) ** 2 + (fy * stretch[1]) ** 2)
    filt = np.exp(-((np.log2(np.maximum(radius, 1e-6)) - np.log2(center)) ** 2) / (2.0 * width * width))
    filt[0, 0] = 0.0
    white = rng.standard_normal((size, size))
    noise = np.real(np.fft.ifft2(np.fft.fft2(white) * filt))
    return noise / (noise.std() + 1e-9)


def fbm(rng, size, base, octaves, gain=0.55, stretch=(1.0, 1.0)):
    """base 周期から倍々に細かくしたノイズの重ね合わせ（標準偏差1に直す）"""
    total = np.zeros((size, size))
    amplitude = 1.0
    frequency = base
    for _ in range(octaves):
        total += band_noise(rng, size, frequency, 0.5, stretch) * amplitude
        amplitude *= gain
        frequency *= 2.0
    return total / (total.std() + 1e-9)


def blur(image, sigma):
    """周期的なガウスぼかし（周波数の空間で掛ける）"""
    fx, fy = frequency_grid(image.shape[0])
    filt = np.exp(-2.0 * (np.pi ** 2) * (sigma ** 2) * ((fx / image.shape[0]) ** 2 + (fy / image.shape[0]) ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(image) * filt))


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def stamp_pits(rng, height, count, radius_range, depth_range, weight=None, rim=0.0):
    """丸いくぼみ（気泡の穴・腐食の穴）を count 個押している。weight（0〜1の画像）が大きい所ほど多く置く。
    rim を付けると、穴のふちを少し盛り上げる。くぼみの深さ（0〜1）の画像を返す"""
    size = height.shape[0]
    pits = np.zeros_like(height)
    placed = 0
    attempts = 0
    while placed < count and attempts < count * 20:
        attempts += 1
        x = rng.uniform(0, size)
        y = rng.uniform(0, size)
        if weight is not None and rng.uniform() > weight[int(y) % size, int(x) % size]:
            continue
        r = rng.uniform(*radius_range)
        depth = rng.uniform(*depth_range)
        extent = int(np.ceil(r * (1.6 if rim > 0 else 1.0))) + 1
        ox = np.arange(-extent, extent + 1)
        xs = (int(x) + ox) % size
        ys = (int(y) + ox) % size
        dx = (np.floor(x) + ox) - x + 0.5
        dy = (np.floor(y) + ox) - y + 0.5
        ddy = np.repeat(dy[:, None], len(ox), axis=1)
        ddx = np.repeat(dx[None, :], len(ox), axis=0)
        # 少しいびつな丸（向きの違う楕円）にしている
        squash = rng.uniform(0.7, 1.3)
        dist = np.sqrt((ddx * squash) ** 2 + (ddy / squash) ** 2) / r
        bowl = np.clip(1.0 - dist * dist, 0.0, 1.0)
        shape = -bowl * depth
        if rim > 0:
            ring = np.exp(-((dist - 1.15) ** 2) / 0.04) * depth * rim
            shape += ring
        height[np.ix_(ys, xs)] += shape
        pits[np.ix_(ys, xs)] = np.maximum(pits[np.ix_(ys, xs)], bowl)
        placed += 1
    return pits


def draw_scratches(rng, height, count, length_range, depth_range, angle_center, angle_spread, width=0.8):
    """細い直線の傷を count 本引いている（座標は画像の大きさで割った余りにして、端をまたいでも続ける）"""
    size = height.shape[0]
    for _ in range(count):
        x = rng.uniform(0, size)
        y = rng.uniform(0, size)
        angle = angle_center + rng.normal(0.0, angle_spread)
        length = rng.uniform(*length_range)
        depth = rng.uniform(*depth_range)
        steps = int(length * 2)
        t = np.linspace(0.0, 1.0, max(steps, 2))
        # 傷の深さは真ん中で深く、両端で消える
        profile = np.sin(np.pi * t) ** 0.6 * depth
        px = x + np.cos(angle) * length * t
        py = y + np.sin(angle) * length * t
        for offset in (-width, 0.0, width):
            ix = np.round(px - np.sin(angle) * offset).astype(int) % size
            iy = np.round(py + np.cos(angle) * offset).astype(int) % size
            falloff = 1.0 if offset == 0.0 else 0.35
            np.minimum.at(height, (iy, ix), height[iy, ix] - profile * falloff)


def height_to_normal(height, strength):
    """高さの画像から、面に沿った座標での法線（x = 列の向き、y = 行の向き、z = 上）を作っている（端は反対側とつなぐ）"""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    n = np.stack([-dx * strength, -dy * strength, np.ones_like(height)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n


def to_byte(x):
    return np.clip(np.round(x * 255.0), 0, 255).astype(np.uint8)


def save_pair(name, height, normal_strength, cavity, roughness, albedo, rust):
    # 高さは 0.5 を平らにして、±0.5 に収まるよう詰めている
    scale = 0.5 / (np.abs(height - height.mean()).max() + 1e-9)
    height01 = (height - height.mean()) * scale + 0.5
    normal = height_to_normal(height, normal_strength)
    normal_rgba = np.dstack([to_byte(normal * 0.5 + 0.5), to_byte(height01)])
    mask_rgba = np.dstack([to_byte(cavity), to_byte(roughness), to_byte(albedo), to_byte(rust)])
    os.makedirs(OUTPUT_DIRECTORY, exist_ok=True)
    Image.fromarray(normal_rgba, "RGBA").save(os.path.join(OUTPUT_DIRECTORY, name + "_normal.png"), optimize=True)
    Image.fromarray(mask_rgba, "RGBA").save(os.path.join(OUTPUT_DIRECTORY, name + "_mask.png"), optimize=True)
    print(name, "書き出し完了")


def make_concrete():
    """打ちっぱなしのコンクリート（タイル1枚 = およそ 2m 四方。1画素 = 約2mm）：
    型枠の板目のすじ・砂の粒・大小の気泡の穴（あばた）・髪の毛ほどのひび・こてで擦れた面のむら"""
    rng = np.random.default_rng(SEED_CONCRETE)
    n = SIZE
    height = np.zeros((n, n))

    # 型枠の板の木目が写った、横に長いすじ（縦に細かく、横にはゆっくり変わる）
    board = band_noise(rng, n, 48.0, 0.45, stretch=(6.0, 1.0))
    height += board * 0.18

    # 面のゆるいうねりと、こてで擦れたむら
    height += fbm(rng, n, 4.0, 3) * 0.25

    # 砂とセメントの細かい粒（一番細かい凹凸）
    grain = fbm(rng, n, 160.0, 2, gain=0.6)
    height += grain * 0.10

    # 気泡の穴（あばた）：小さい穴をたくさん、大きい穴を少し。固まる前に浮いた泡なので、所々に集まる
    cluster = smoothstep(-0.3, 1.4, fbm(rng, n, 6.0, 2))
    pits_small = stamp_pits(rng, height, 2600, (1.2, 2.6), (0.35, 0.8), weight=0.25 + 0.75 * cluster)
    pits_large = stamp_pits(rng, height, 240, (3.0, 7.0), (0.8, 1.6), weight=cluster, rim=0.08)
    pits = np.maximum(pits_small, pits_large)

    # 髪の毛ほどの細いひび（ノイズの0になる線を細く取り出し、所々だけ残す）
    crack_source = band_noise(rng, n, 5.0, 0.35)
    crack_line = 1.0 - smoothstep(0.0, 0.03, np.abs(crack_source))
    crack_keep = smoothstep(0.8, 1.5, fbm(rng, n, 3.0, 2))
    cracks = crack_line * crack_keep
    height -= cracks * 0.55

    # くぼみの暗さ：すぐ周りより低い所（穴・ひび・すじの谷）ほど暗く。広いむらは計算の汚れ（wallSurface.hlsli）に任せ、
    # ここでは数ミリの凹みだけを暗くしている（広く暗くすると、壁全体がカビたまだらに見えるため）
    local = height - blur(height, 2.5)
    cavity = np.clip(1.0 + local * 0.6, 0.0, 1.0)
    cavity = np.minimum(cavity, 1.0 - pits * 0.55)
    cavity = np.minimum(cavity, 1.0 - cracks * 0.6)

    # 粗さ：こてで擦れて少しなめらかになった所と、粉っぽい所のむら。穴の中はざらざら
    rough_variation = fbm(rng, n, 10.0, 3) * 0.10 - local * 0.15 + pits * 0.12
    roughness = 0.5 + rough_variation

    # 色の濃淡：セメントのむら（大きい）と砂粒（細かい）。穴とひびの中は暗く
    albedo = 0.5 + fbm(rng, n, 5.0, 4) * 0.018 + grain * 0.02 - pits * 0.10 - cracks * 0.06

    rust = np.zeros((n, n))
    save_pair("concrete", height, CONCRETE_NORMAL_STRENGTH, cavity, roughness, albedo, rust)


def make_metal():
    """古い鉄（タイル1枚 = およそ 1m 四方。1画素 = 約1mm）：
    塗装面のゆず肌・小さな打痕・擦れ傷・錆の膨れ（ブリスター）・腐食の穴・剥がれた塗膜の段差"""
    rng = np.random.default_rng(SEED_METAL)
    n = SIZE
    height = np.zeros((n, n))

    # 錆のまだら（A に入れて、シェーダーの大きな錆の範囲と掛け合わせる）
    rust_field = fbm(rng, n, 5.0, 5, gain=0.6)
    rust = smoothstep(-0.2, 0.9, rust_field)

    # 塗装や圧延の面のゆず肌（細かくやわらかいうねり）
    height += band_noise(rng, n, 90.0, 0.5) * 0.05
    # 板のゆるい歪みと打痕
    height += fbm(rng, n, 3.0, 2) * 0.12
    dents = np.zeros((n, n))
    stamp_pits(rng, dents, 18, (14.0, 40.0), (0.6, 1.2))
    height += blur(dents, 3.0) * 0.35

    # 塗膜の剥がれ：錆の所で塗膜が浮いて剥がれ、地の鉄との間に段差ができる
    flake_edge = smoothstep(0.30, 0.38, rust + band_noise(rng, n, 40.0, 0.5) * 0.08)
    height -= flake_edge * 0.35

    # 錆の膨れ（盛り上がり）と、ざらざらの錆の粒
    blisters = np.zeros((n, n))
    stamp_pits(rng, blisters, 900, (2.0, 6.0), (0.4, 1.0), weight=rust)
    height -= blur(blisters, 0.8) * 0.45   # 押した穴を反転して膨れにしている
    rust_grain = fbm(rng, n, 140.0, 2, gain=0.7)
    height += rust_grain * 0.16 * rust

    # 腐食の穴（錆の濃い所ほど多い）
    pits = stamp_pits(rng, height, 2200, (0.9, 2.4), (0.4, 1.0), weight=rust ** 1.5)

    # 擦れ傷：だいたい同じ向きの細い傷（手や物が当たる向き）と、ばらばらの向きの傷。錆の上には残りにくい
    scratch_height = np.zeros((n, n))
    draw_scratches(rng, scratch_height, 420, (20.0, 140.0), (0.15, 0.45), 0.35, 0.25)
    draw_scratches(rng, scratch_height, 140, (10.0, 60.0), (0.10, 0.35), 0.0, 1.6)
    scratch_height *= (1.0 - rust)
    height += scratch_height
    scratches = np.clip(-scratch_height / 0.3, 0.0, 1.0)

    local = height - blur(height, 2.5)
    cavity = np.clip(1.0 + local * 0.8, 0.0, 1.0)
    cavity = np.minimum(cavity, 1.0 - pits * 0.6)

    # 粗さ：錆はざらざら、傷の所は地の金属が出てなめらか、拭き跡のむら
    roughness = 0.5 + rust * 0.18 + rust_grain * 0.05 * rust - scratches * 0.22 + fbm(rng, n, 12.0, 3) * 0.06

    # 色の濃淡：錆の濃淡と、傷で明るくなった所
    albedo = 0.5 + rust_grain * 0.06 * rust + scratches * 0.15 - pits * 0.12 + fbm(rng, n, 8.0, 3) * 0.02

    save_pair("metal", height, METAL_NORMAL_STRENGTH, cavity, roughness, albedo, rust)


def make_wood():
    """古い板の木（タイル1枚 = およそ 1m 四方。木目は画像の横に流れる）：
    年輪の濃淡・繊維の細いすじ・木目に沿った割れ・節・角の打痕と、溝に溜まった汚れ"""
    rng = np.random.default_rng(SEED_WOOD)
    n = SIZE
    y = np.arange(n)[:, None] * np.ones((1, n))

    # 年輪：行（縦）の向きの縞を、横に長くゆっくりうねらせている。縞の数は整数にして、上下の端でつなげる
    warp = band_noise(rng, n, 2.0, 0.5, stretch=(4.0, 1.0)) * 14.0 + band_noise(rng, n, 6.0, 0.5, stretch=(3.0, 1.0)) * 4.0
    ring_count = 46
    phase = (y + warp) / n * ring_count
    ring = 0.5 + 0.5 * np.sin(2.0 * np.pi * phase)
    # 年輪の中の晩材（色の濃い細い帯）を鋭くしている
    latewood = smoothstep(0.72, 0.95, ring)

    # 繊維：横にとても長い、細かいすじ
    fiber = band_noise(rng, n, 150.0, 0.45, stretch=(14.0, 1.0))
    fiber_coarse = band_noise(rng, n, 50.0, 0.5, stretch=(10.0, 1.0))

    height = np.zeros((n, n))
    height -= latewood * 0.30          # 柔らかい早材がすり減り、晩材が少し残る（ここでは晩材の帯を溝として描く）
    height += fiber * 0.10 + fiber_coarse * 0.08
    height += fbm(rng, n, 3.0, 2) * 0.12   # 板のゆるい反り

    # 節：いくつかの楕円の盛り上がりと、その周りに曲がる木目
    knots = np.zeros((n, n))
    for _ in range(3):
        cx, cy = rng.uniform(0, n), rng.uniform(0, n)
        rx, ry = rng.uniform(14, 26), rng.uniform(8, 14)
        xs = np.arange(n)[None, :] - cx
        ys = np.arange(n)[:, None] - cy
        xs = (xs + n / 2) % n - n / 2
        ys = (ys + n / 2) % n - n / 2
        d = np.sqrt((xs / rx) ** 2 + (ys / ry) ** 2)
        knots = np.maximum(knots, np.clip(1.2 - d, 0.0, 1.0))
    height += smoothstep(0.0, 0.6, knots) * 0.25

    # 木目に沿った割れ（細く長く、深い）と、角や面の打痕
    cracks = np.zeros((n, n))
    draw_scratches(rng, cracks, 26, (80.0, 360.0), (0.6, 1.2), 0.0, 0.015, width=0.6)
    height += cracks
    crack_mask = np.clip(-cracks / 0.6, 0.0, 1.0)
    dents = np.zeros((n, n))
    stamp_pits(rng, dents, 60, (3.0, 9.0), (0.3, 0.8))
    height += blur(dents, 1.0) * 0.5

    local = height - blur(height, 3.0)
    cavity = np.clip(1.0 + local * 0.8, 0.0, 1.0)
    cavity = np.minimum(cavity, 1.0 - crack_mask * 0.7)

    # 粗さ：繊維の毛羽立ち（ざらざら）と、手で擦れてなめらかになった所
    # （ニスの残った机や扉のつやを消さないよう、広いむらは弱くしている）
    roughness = 0.5 + fiber * 0.04 + latewood * 0.05 + fbm(rng, n, 6.0, 3) * 0.025 + crack_mask * 0.15

    # 色の濃淡：晩材の濃い帯・繊維・節の濃い色・割れの中の汚れ
    albedo = (0.53 - latewood * 0.10 + (ring - 0.5) * 0.04 + fiber * 0.025 + fiber_coarse * 0.02
              - smoothstep(0.2, 0.9, knots) * 0.14 - crack_mask * 0.15 + fbm(rng, n, 4.0, 3) * 0.012)

    save_pair("wood", height, WOOD_NORMAL_STRENGTH, cavity, roughness, albedo, np.zeros((n, n)))


def make_paint():
    """古い塗装面（タイル1枚 = およそ 1m 四方。鉄の扉・照明の本体・塗った木の扉）：
    吹き付け塗装のゆず肌・刷毛の跡・塗膜が剥げて下地が出た所（段差）・細かい傷・小さな打痕・埃"""
    rng = np.random.default_rng(SEED_PAINT)
    n = SIZE
    height = np.zeros((n, n))

    # ゆず肌（細かくやわらかいうねり）と、縦の刷毛の跡（とても弱く）
    height += band_noise(rng, n, 110.0, 0.5) * 0.06
    height += band_noise(rng, n, 70.0, 0.45, stretch=(1.0, 8.0)) * 0.035
    height += fbm(rng, n, 3.0, 2) * 0.08

    # 塗膜の剥げ：まだらの所々で塗膜がなくなり、下地まで段差になる。剥げの縁はぎざぎざ
    chip_source = fbm(rng, n, 7.0, 5, gain=0.62) + band_noise(rng, n, 60.0, 0.5) * 0.25
    chips = smoothstep(1.55, 1.75, chip_source)
    height -= chips * 0.45

    # 細かい傷と小さな打痕
    scratch = np.zeros((n, n))
    draw_scratches(rng, scratch, 260, (15.0, 110.0), (0.12, 0.35), 0.2, 0.9)
    height += scratch
    scratches = np.clip(-scratch / 0.3, 0.0, 1.0)
    dents = np.zeros((n, n))
    stamp_pits(rng, dents, 25, (8.0, 24.0), (0.5, 1.0))
    height += blur(dents, 2.0) * 0.3

    local = height - blur(height, 2.5)
    cavity = np.clip(1.0 + local * 0.7, 0.0, 1.0)
    cavity = np.minimum(cavity, 1.0 - chips * 0.25)

    # 粗さ：剥げた下地はざらざら、傷は少しなめらか、埃のむら
    dust = fbm(rng, n, 5.0, 3)
    roughness = 0.5 + chips * 0.22 - scratches * 0.10 + dust * 0.05

    # 色の濃淡：剥げた所は暗い下地（錆止め・木地）、傷は明るく、埃のむら
    albedo = 0.5 - chips * 0.16 + scratches * 0.10 + dust * 0.02

    save_pair("paint", height, PAINT_NORMAL_STRENGTH, cavity, roughness, albedo, chips)


if __name__ == "__main__":
    targets = sys.argv[1:] or ["concrete", "metal", "wood", "paint"]
    if "concrete" in targets:
        make_concrete()
    if "metal" in targets:
        make_metal()
    if "wood" in targets:
        make_wood()
    if "paint" in targets:
        make_paint()
