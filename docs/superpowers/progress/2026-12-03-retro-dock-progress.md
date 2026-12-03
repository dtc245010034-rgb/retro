# SDD ledger — plan: docs/superpowers/plans/2026-12-03-retro-dock-plan.md
Ruling: lam tai cho tren nhanh retro-dock, khong worktree — mot board, mot cong serial — it rui ro.
Nguong han muc: dung truoc khi giao task neu 5h >= 75% hoac tuan >= 85%. Model sonnet (5.5), effort high.
| Cap/task | Kiem | Ket qua |
|---|---|---|
| 1-6 | partitions.csv | khop |
| 2-5 | mockup -> ui | Task 5 cho nguoi dung duyet |
| 3-4,3-5 | cleanText, bo ky tu font | khop |
| 4-5,4-6 | Model/Settings/Key | khop |
| 5-6 | uiInit/uiSync | khop |
| tung task 1..6 | test vs code | 1 can mat khau Wi-Fi tu nguoi dung; con lai khop |
Ruling: Wi-Fi Task 1 nhap bang script getpass do nguoi dung tu chay; phan khong Wi-Fi do truoc — khong doi nguoi.
Ruling: Task 3,4 duoc lam truoc khi mockup duyet; Task 5 thi khong.
Task 1: minor (deferred): xoa mat khau Wi-Fi trong NVS namespace spike truoc firmware that; PANIC_RE bat ca chu "panic" trong JSON; chua biet stack https khi TLS.
Task 1: Ruling: doi bang phan vung — bo zb_storage/zb_fct (core 4.0.0 khong dung), chuyen nvs sang 0xFD0000 dai 0x20000 (128 KB) — 20 KB khong chac du 10 thiet bi Zigbee — neu sai: nap lai bang cu.
Task 1: buoc 30 phut co Wi-Fi cho nguoi dung nhap mat khau (ruling san), khong chan Task 2-4.
Task 1: fix round 1/5 (3 addressed, 0 open; commits 698e2af..674d4d3)
Task 1: minor (deferred): measure.py dem ca evt:error cua lenh Serial; nhan "init_errors" hoi lech.
Task 1: complete (commits 962631f..674d4d3, review clean). CON NO: chay 30 phut co Wi-Fi + HTTPS, cho nguoi dung nhap mat khau.
Task 2: dispatched, BASE 674d4d3 (5h 45%, tuan 7%)
Task 1: Wi-Fi: mang thu nhat that bai 2 lan (ma 0/36), mang thu hai noi duoc nhung cham (disc 23 lan truoc khi len); HTTPS 200 ok, min heap 77064. measure 30 phut dang chay, log spike30.log
Task 2: implementer xong 6b30c7b, dang soat; da gui anh cho nguoi dung duyet (CHUA duyet). 5h 68%, lam moi 16:00Z.
Task 2: review = Needs fixes. Open: (1) nguoi gui dai chi doc duoc qua marquee, khong duoc kiem; (2) marquee ping-pong khac LVGL circular.
Task 2: Ruling: nguoi gui dai xuong dong du, nam o dau vung cuon cua man chi tiet; ten app dai dung chay mot chieu dung kieu LVGL SCROLL_CIRCULAR; sua luon dau chu hoa hut 1,5 px va khe giua ten app va gio; verify.py kiem cuoi marquee — spec muc 4 doi hien du — sai thi sua lai mockup.
Task 2: fix round 1 gop voi y kien nguoi dung, giao SAU khi han 5h lam moi (23:00 gio VN).
Task 1: do 30 phut PASS (min 76884, https 59/59, 0 reset) commit 433c360. XONG HAN. Chang 3: dieu tra noi Wi-Fi cham/that bai.
2026-12-03 toi: nguoi dung nghi, mai lam tiep. Hen 23:01 da huy. Viec dau tien: Task 2 fix round 1 (BASE 6b30c7b), chua giao. Anh mockup da chep vao thu muc nay. Xem 'Lam tiep tu day' trong context.md.
