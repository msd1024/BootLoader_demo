目前版本实现功能：
基于STM32F103C8T6
移植ST官方的x-cube-iap工程内文件
实现flash_if进行单个分区的flash擦除和写入、移植官方的ymodem文件

未实现功能：（计划后续升级功能）
使用双分区实现 appA 和 appB，metadata 元数据（可以存放在flash的末页或者外接的flash）

实现双分区后，进一步还可以实现OTA：
W5500+Onenet：
（socket1） MQTT协议控制下发升级指令;
(socket2)HTTP协议在给定url地址获取bin文件进行升级;

