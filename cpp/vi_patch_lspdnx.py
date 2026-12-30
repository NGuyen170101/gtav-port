import glob, os, sys

src_dir = sys.argv[1]

# Exact quoted string replacements (100% safe, case-sensitive, never touches model names or C++ identifiers)
EXACT = {
    '"Scene"': '"Hien truong"',
    '"Tools"': '"Cong cu"',
    '"Dispatch"': '"Tin bao"',
    '"Megaphone"': '"Loa phong thanh"',
    '"DLS"': '"Coi & Den"',
    '"POLICE LOCKER"': '"TU DO CANH SAT"',
    '"POLICE GARAGE"': '"BAI XE CANH SAT"',
    '"CHARACTER OPTIONS"': '"TUY CHON NHAN VAT"',
    '"VEHICLE OPTIONS"': '"CHON XE TUAN TRA"',
    '"Go On Duty"': '"Vao ca truc (10-8)"',
    '"Go Off Duty"': '"Nghi ca truc (10-7)"',
    '"Status"': '"Trang thai"',
    '"Duty"': '"Ca truc"',
    '"Outfit"': '"Dong phuc"',
    '"Last Duty Outfit"': '"Dong phuc gan nhat"',
    '"Head"': '"Dau / Mu"',
    '"Arms"': '"Tay ao"',
    '"Accessories"': '"Phu kien"',
    '"Gear"': '"Trang bi"',
    '"Insignia"': '"Phu hieu"',
    '"Props"': '"Kinh / Mu"',
    '"Inventory"': '"Vu khi"',
    '"Confirm"': '"Xac nhan vao ca"',
    '"Speed Radar"': '"Radar toc do"',
    '"Speedgun"': '"Sung ban toc do"',
    '"Radar Radius"': '"Tam quet Radar"',
    '"Radar Threshold"': '"Nguong vi pham"',
    '"Radar Units"': '"Don vi toc do"',
    '"Available for calls"': '"Nhan tin bao tu dong"',
    '"Callout frequency"': '"Tan suat tin bao"',
    '"Current callout"': '"Nhiem vu hien tai"',
    '"Callout Manager"': '"Danh sach nhiem vu"',
    '"End current callout"': '"Ket thuc nhiem vu"',
    '"Request Backup"': '"Goi chi vien"',
    '"Dismiss Backup"': '"Giai tan chi vien"',
    '"Prisoner Transport"': '"Xe ap giai tu nhan"',
    '"Tow Truck"': '"Goi xe cau (Tow)"',
    '"Call EMS"': '"Goi cuu thuong EMS"',
    '"Ask for ID"': '"Kiem tra giay to"',
    '"Frisk"': '"Luc soat nguoi"',
    '"Search Vehicle"': '"Luc soat xe"',
    '"Breathalyzer"': '"Do nong do con"',
    '"Drug Swab"': '"Test ma tuy"',
    '"Issue Citation"': '"Lap bien ban phat"',
    '"Issue Warning"': '"Canh cao & tha"',
    '"Order out of vehicle"': '"Yeu cau xuong xe"',
    '"End Stop"': '"Ket thuc kiem tra"',
    '"On"': '"Bat"',
    '"Off"': '"Tat"',
    '"None"': '"Khong co"',
    '"Normal"': '"Binh thuong"',
    '"Open menu"': '"Mo Menu LSPD"',
    '"Backup menu"': '"Menu Chi vien"',
    '"CompuTeLink"': '"May tinh MDT"',
}

# Substring replacements inside string literals for prompts & hints
SUBS = [
    ('LSPDNX - TOOLS', 'LSPD - CONG CU'),
    ('LSPDNX - DISPATCH', 'LSPD - TIN BAO'),
    ('LSPDNX - SCENE', 'LSPD - HIEN TRUONG'),
    ('LSPDNX - MEGAPHONE', 'LSPD - LOA PHONG THANH'),
    ('LSPDNX - DLS', 'LSPD - COI & DEN'),
    ('LSPDNX - BACKUP', 'LSPD - CHI VIEN'),
    ('LSPDNX - TRAFFIC STOP', 'LSPD - DUNG XE KIEM TRA'),
    ('LSPDNX - CALLOUT', 'LSPD - NHIEM VU'),
    ('LSPDNX - CUSTODY', 'LSPD - BAT GIU'),
    ('LSPDNX - COMPULITE', 'LSPD - MAY TINH MDT'),
    ('LSPDNX - COMPUTELINK', 'LSPD - MAY TINH MDT'),
    ('Change duty at a station locker room', 'Hay den phong tu do tai don canh sat de vao ca'),
    ('End your shift and restore your civilian character.', 'Ket thuc ca truc va tro lai trang phuc dan thuong.'),
    ('D-Pad: navigate / adjust', 'Mui ten: chon / chinh'),
    ('A: select', '[CHON]: xac nhan'),
    ('B: close', '[QUAY LAI]: dong'),
    ('B: back', '[QUAY LAI]: lui'),
    ('LB + D-pad Up', '[MENU LSPD]'),
    ('LB + D-pad Right', '[CHI VIEN]'),
    ('D-pad Right Duty', '[TUONG TAC] Mo Tu Do / Ca truc'),
    ('D-pad Right Garage', '[TUONG TAC] Mo Bai Xe Canh Sat'),
    ('D-pad Right', '[TUONG TAC]'),
    ('D-pad Left', '[DEN / DUNG XE]'),
    ('D-pad Down', '[COI / TIN BAO]'),
    ('D-pad Up', '[MDT]'),
]

patched_files = 0
for path in glob.glob(os.path.join(src_dir, '*.cpp')) + glob.glob(os.path.join(src_dir, '*.h')):
    if os.path.basename(path) in ('selftest.cpp', 'selftest.h', 'dls_mem.cpp'):
        continue
    orig = open(path, 'r', encoding='utf-8', errors='ignore').read()
    text = orig
    for k, v in EXACT.items():
        text = text.replace(k, v)
    for k, v in SUBS:
        text = text.replace(k, v)
    if text != orig:
        open(path, 'w', encoding='utf-8').write(text)
        patched_files += 1

print(f'Vietnamese localization patched {patched_files} files.')