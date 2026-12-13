### Прошивка (потребуется serial кабель)

0) Запомните MACи сетевых (если критично)

1) Берем serial кабель и комп на linux (я использую debian 13, можете также юзать в виртуалке или загружаться в него с флешки), и ставим пакет
   ```
   apt install u-boot-tools
   ```

2) Запускаем загрузку u-boot по serial
   ```
   kwboot -t -b u-boot-wtplug_tc.kwb -B 115200 /dev/ttyUSB0
   ```
   и через пару секунд подаем питание на тонкий клиент - начнется передача u-boot.
   Оказавшись в u-boot прерываем загрузку.

3) Пункт разделяется на два в зависимости от источника файлов прошивки - tftp (крайний сетевой порт) или usb флешка (mbr, один раздел, fat32)

3a) Tftp - назначьте тонкому ip из своей подсети, укажите адрес tftp сервера с файлами, и загрузите с него u-boot 
```
setenv ipaddr 192.168.165.123
setenv serverip 192.168.165.3
tftpboot 0x800000 u-boot-wtplug_tc.kwb
```

3b) Флешка  - вставьте её, просканируйте usb, и загрузите с нее u-boot
```
usb start
load usb 0:1 0x800000 u-boot-wtplug_tc.kwb
```

4) Стираем NAND и прошиваем скаченный u-boot
   ```
   nand erase.chip
   nand write 0x800000 u-boot ${filesize}
   reset
   ```

5) Восстанавливаем MACи
   ```
   setenv ethaddr 02:50:43:13:50:e6
   setenv eth1addr 02:50:43:ff:50:8f
   ```
   заодно и адреса можно дописать (в случае с tftp)
   ```
   setenv ipaddr 192.168.165.123
   setenv serverip 192.168.165.3
   ```
   сохраняем MACи и адреса в env
   ```
   saveenv
   ```
