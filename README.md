# Rakhsh (`rak`) — زبان برنامه‌نویسی رخش (v2.1)

زبان برنامه‌نویسی مستقل و دوزبانه (**فارسی + انگلیسی**) با پسوند `.rak` و هسته اختصاصی C برای ساخت **وب‌سایت بدون HTML** و **یادگیری ماشین**.

## نصب و اجرا در ترموکس (اندروید)
```bash
pkg install -y clang git
git clone https://github.com/USERNAME/rakhsh.git && cd rakhsh
clang -O2 rakhsh.c -o $PREFIX/bin/rak -lm
rak pro_site.rak
```

## نصب و اجرا در لینوکس (اوبونتو)
```bash
make
./rak pro_site.rak
```

پس از اجرا، مرورگر کروم را باز کنید و به آدرس `http://localhost:8080` بروید.
