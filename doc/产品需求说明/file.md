NTC文件模块数据结构设计
存储区域布局
1. 配置区 (4kB, 地址: 0x0000-0x0FFF)
系统参考电压: uint32_t (mV)
背光亮度: uint32_t (0-255)
保留空间用于未来扩展
2. 通道配置区 (16kB, 地址: 0x1000-0x4FFF)
每个通道4kB (0x1000-0x1FFF, 0x2000-0x2FFF, 0x3000-0x3FFF, 0x4000-0x4FFF)
每个通道配置结构：
上电阻阻值: uint32_t (Ω)
参考电压: uint32_t (mV)
当前使用的NTC表索引: uint8_t (0-9, 0xFF=未选择)
当前温度: int16_t (0.1°C单位)
保留空间
3. NTC表存储区 (40kB, 地址: 0x5000-0x9FFF)
10个表，每个表4kB扇区
表索引0-9对应地址: 0x5000, 0x6000, 0x7000, ..., 0xD000
数据结构定义
NTC表结构 (每个表最大4kB)
struct ntc_table {
    uint32_t magic_num ;            /* Magic number */
    uint32_t crc32;                /* CRC32 verification */
    int16_t temp_min;              /* Minimum temperature (0.1°C) */
    uint8_t temp_step;             /* Temperature step (0.1°C) */
    uint16_t data_length;          /* Number of resistance entries */
    uint32_t resistance_table[];   /* Resistance values in ohms */
    char manufacturer[12];         /* Manufacturer name (null-terminated) */
    uint32_t part_number;          /* Part number (32-bit) */
};
配置区结构
struct system_config {
    uint32_t magic_num ;            /* Magic number */    
    uint32_t crc32;
    uint32_t reference_voltage;    /* System reference voltage (mV) */
    uint8_t backlight_brightness;   /* Backlight brightness (0-255) */
};
通道配置结构
struct channel_config {
    uint32_t magic_num ;            /* Magic number */    
    uint32_t crc32;
    uint32_t pullup_resistor;      /* Pull-up resistor (Ω) */
    uint32_t reference_voltage;    /* Channel reference voltage (mV) */
    uint8_t ntc_table_index;       /* NTC table index (0-9, 0xFF=not selected) */
    int16_t current_temp;          /* Current temperature (0.1°C) */
};
实现文件
src/ntc_storage.h - 数据结构定义和接口声明
存储区域地址宏定义
数据结构定义
读写接口函数声明
src/ntc_storage.c - 存储操作实现
Flash读写函数（需要根据实际Flash驱动实现）
配置区读写接口
通道配置读写接口
NTC表读写接口
数据校验和验证函数
关键设计要点
所有温度使用0.1°C单位（int16_t）
温度步进使用0.1°C单位（uint8_t）
参考电压使用mV（uint32_t）
电阻使用Ω（uint32_t）
NTC表索引使用0-9（uint8_t，0xFF表示未选择）
背光亮度0-255（uint8_t）
不使用浮点数
数据结构使用__packed确保紧凑存储
需要实现CRC校验确保数据完整性