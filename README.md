# Discord Silence (Windows, GD 2.2091, Geode 6.1.0)

Đến mốc % đã đặt: bạn không nghe Discord nữa, nhưng mọi người vẫn nghe mic của bạn.

## Build trên máy
Cần Visual Studio (C++), CMake, Geode CLI và SDK 6.1.0.

    geode sdk update
    geode sdk install-binaries
    geode build

## Build bằng GitHub (không cần cài gì)
Đưa toàn bộ thư mục (kể cả `.github`) lên một repo, mở tab Actions,
đợi build xong rồi tải artifact `discord-silence`. Chép file `.geode` vào
`Geometry Dash\geode\mods`.

## Trước khi dùng
Đổi `yourname` trong `mod.json` thành tên của bạn (chữ thường, không dấu cách).

## Nút trong menu pause
Nút **Discord** ở góc trên bên trái màn hình pause. Chấm ở góc nút:
xanh là mute đang bật cho level này, đỏ là đang tắt.

Bấm nút để bật/tắt mute và đặt %. Cả hai được nhớ riêng từng level.
Level mới: bật, 50%. Setting "Bat mod" tắt thì mọi level đều không mute.

Level tự làm trong editor được nhận theo tên, đổi tên thì mất cài đặt riêng.

## Kiểm tra nhanh
1. Vào voice, đặt % thấp trong bảng (ví dụ 5) rồi chơi một level thường.
2. Đến mốc: nghe âm báo, Volume Mixer hiện Discord bị mute, bạn bè vẫn nghe bạn.
3. Chết / pause / thoát: Discord có tiếng lại.

## Lưu ý
- Chỉ mute khi bạn đang ở trong voice (nhận biết qua việc Discord đang dùng micro).
  Không mở Discord hoặc không ở voice thì không mute, không phát âm báo.
- Âm báo theo âm lượng Windows của Geometry Dash trong Volume Mixer, phát ở thiết bị mặc định.
- Chưa áp dụng cho level platformer.
- Nếu bạn tự mute Discord trong Volume Mixer thì mod không đụng vào.
- Nếu Discord vẫn câm sau khi game crash: mở lại game, hoặc bật lại trong Volume Mixer.
