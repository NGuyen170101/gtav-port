# GTA V Android 1.73 Police Mode (LSPD Native Mod)

Bo khung C++ (ARM64 NDK) + Overlay HUD (Java -> Smali) duoc build tu dong bang GitHub Actions cho ban GTA V Android Native Port 1.73 (`com.thegwchr.fuzzy`).

## Tinh nang v1.0
- **Vao / Ra Ca Truc:** Doi nhan vat sang LSPD (`s_m_y_cop_01`), bat Never Wanted, cap dui cui + sung dien + sung luc + shotgun, goi xe tuan tra `police3`.
- **Nhan Callout:** Tu dong sinh su co (xe bo chay hoac doi tuong co vu khi) tren nut duong gan nhat, gan diem do + chi duong GPS.
- **Chan Xe (Traffic Stop):** Ep xe nghi pham dung lai va yeu cau gio tay dau hang.
- **Cong Tay & Ap Giai:** Cong tay nghi pham, dua len ghe sau xe tuan tra, lai ve don Mission Row LSPD (`441, -981, 30.6`) de ban giao va cong diem.
- **Goi Chi Vien (Backup):** Dieu dong xe canh sat + 2 si quan LSPD ho tro.

## Cach build qua GitHub Actions
1. Tao mot repo moi tren GitHub (Public hoac Private deu duoc), vi du `gtav-android-police-mod`.
2. Giai nen file zip nay va push toan bo cac file (bao gom ca thu muc an `.github/`) len nhanh `main`.
3. Vao tab **Actions** -> doi khoang 1-2 phut de job **Build GTA V Android 1.73 Police Mod** chay xong.
4. Tai file **Artifacts -> `police-mod-1.73-dropin.zip`**.
5. Lam theo file `INSTALL_PATCH.txt` ben trong goi vua tai de nhung vao `gtav_173` va dong goi lai APK.
