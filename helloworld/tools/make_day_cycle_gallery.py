"""Assemble captures exported by the production C scene renderer."""
from pathlib import Path
import argparse
from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("captures", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    font_path = Path(__file__).resolve().parents[1] / "ui/fonts/NotoSansKR-Regular.otf"
    title = ImageFont.truetype(str(font_path), 24)
    small = ImageFont.truetype(str(font_path), 17)
    panels = [
        ("01-sunrise", "일출 후 20분", "설정 문구 3개 / 따뜻한 새벽빛"),
        ("02-noon", "한낮", "설정 문구 3개 / 푸른 하늘"),
        ("03-sunset", "일몰 30분 전", "설정 문구 3개 / 노을"),
        ("04-evening", "일몰 후 30분", "행복한 저녁!!"),
        ("05-night", "오후 9:30", "꿀잠 자는 밤!!"),
        ("06-midnight", "다음 날 오전 12:10", "자정에도 달의 궤도 유지"),
        ("07-dawn", "다음 날 오전 4:00", "오늘 하루도 Good!!"),
        ("08-next-sunrise", "다음 일출 후 1분", "설정한 문구 자동 복원"),
    ]
    sheet = Image.new("RGB", (4 * 496 + 16, 2 * 558 + 86), "#101923")
    draw = ImageDraw.Draw(sheet)
    draw.text((20, 12), "동탄 · 시간대별 실제 렌더링 미리보기", font=title, fill="#f0f4fa")
    draw.text((20, 45), "2026.11.30~12.01 / 시각만 주입 · 맑음/적은 구름 고정 · 실제 일출·일몰·달 위상 사용", font=small, fill="#a6b6c9")
    for i, (name, label, desc) in enumerate(panels):
        shot = Image.open(args.captures / f"{name}.ppm").convert("RGB")
        shot.save(args.output / f"{name}.png")
        x, y = 16 + (i % 4) * 496, 84 + (i // 4) * 558
        sheet.paste(shot, (x, y))
        draw.text((x + 6, y + 486), label, font=title, fill="#f0f4fa")
        draw.text((x + 6, y + 520), desc, font=small, fill="#a6b6c9")
    sheet.save(args.output / "overview.png")

    phase_sheet = Image.new("RGB", (4 * 300, 305), "#101923")
    draw = ImageDraw.Draw(phase_sheet)
    draw.text((18, 10), "달 위상 비교 · 같은 시각에서 위상만 변경한 테스트", font=title, fill="#f0f4fa")
    phases = [("moon-waxing-crescent", "초승달"), ("moon-first-quarter", "상현달"),
              ("moon-full", "보름달"), ("moon-waning-crescent", "그믐달")]
    for i, (name, label) in enumerate(phases):
        shot = Image.open(args.captures / f"{name}.ppm").convert("RGB")
        shot.save(args.output / f"{name}.png")
        # The night arc places the moon close to upper centre at midnight.
        crop = shot.crop((180, 0, 268, 88)).resize((240, 240), Image.Resampling.NEAREST)
        phase_sheet.paste(crop, (i * 300 + 30, 51))
        draw.text((i * 300 + 18, 263), label, font=title, fill="#f0f4fa")
    phase_sheet.save(args.output / "moon-phases.png")
    water_sheet = Image.new("RGB", (3 * 496 + 16, 585), "#101923")
    draw = ImageDraw.Draw(water_sheet)
    draw.text((20, 10), "물 입자 색 비교 / 같은 기기 렌더러", font=title, fill="#f0f4fa")
    lighting = [("02-noon", "낮 / 기존 입자색"), ("05-night", "밤 / 달 아래 은은한 반사"),
                ("moon-full", "보름달 가정 / 더 강한 달빛 반사")]
    for i, (name, label) in enumerate(lighting):
        water_sheet.paste(Image.open(args.output / f"{name}.png"), (16 + i * 496, 52))
        draw.text((22 + i * 496, 542), label, font=title, fill="#f0f4fa")
    water_sheet.save(args.output / "particle-lighting.png")
    slider_sheet = Image.new("RGB", (4 * 496 + 16, 585), "#101923")
    draw = ImageDraw.Draw(slider_sheet)
    draw.text((20, 10), "시간 슬라이더 / 날씨는 고정 · 버튼 위치와 화면 시간 동기화", font=title, fill="#f0f4fa")
    slider_panels = [("slider-minus12", "왼쪽 끝 / -12시간"), ("slider-realtime", "가운데 / 실시간"),
                     ("slider-plus12", "오른쪽 끝 / +12시간"), ("slider-return-half", "복귀 중간 / +6시간")]
    for i, (name, label) in enumerate(slider_panels):
        shot = Image.open(args.captures / f"{name}.ppm").convert("RGB")
        shot.save(args.output / f"{name}.png")
        slider_sheet.paste(shot, (16 + i * 496, 52))
        draw.text((22 + i * 496, 542), label, font=title, fill="#f0f4fa")
    slider_sheet.save(args.output / "time-slider.png")
    print(args.output / "overview.png")
    print(args.output / "moon-phases.png")
    print(args.output / "particle-lighting.png")
    print(args.output / "time-slider.png")


if __name__ == "__main__":
    main()
