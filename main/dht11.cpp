#include "dht11.h"

void gpio_init_parm(gpio_num_t gpio_num, gpio_mode_t gpio_mode)
{
    gpio_pad_select_gpio(gpio_num);
    gpio_set_direction(gpio_num, gpio_mode);
}

//读取一个字节数据
uint8_t read_one_byte(void)
{
    uint8_t i, one_byte_data = 0, data_flag, data_temp;

    for (i = 0; i < 8; i++)
    {
        data_flag = 2;
        // 等待IO口变低，变低后，通过延时去判断是0还是1
        while ((gpio_get_level(DHT11_PIN) == 0) && data_flag++)
            ets_delay_us(10);
        ets_delay_us(35); //延时35us
        data_temp = 0;

        // 如果这个位是1，35us后，还是1，否则为0
        if (gpio_get_level(DHT11_PIN) == 1)
            data_temp = 1;

        data_flag = 2;
        // 等待IO口变高，变高后，表示可以读取下一位
        while ((gpio_get_level(DHT11_PIN) == 1) && data_flag++)
            ets_delay_us(10);
        if (data_flag == 1)
            break;
        one_byte_data <<= 1;
        one_byte_data |= data_temp;
    }
    return one_byte_data;
}

void DHT11(uint8_t *Temp, uint8_t *Temp_decimal, uint8_t *Humi, uint8_t *Humi_decimal)
{
    uint8_t Temp_H, Temp_L, RH_H, RH_L, check_data, data_flag, data_temp;

    gpio_init_parm(DHT11_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT11_PIN, 0);
    vTaskDelay(20 / portTICK_PERIOD_MS); // >19MS
    gpio_set_level(DHT11_PIN, 1);
    gpio_init_parm(DHT11_PIN, GPIO_MODE_INPUT); // 输入
    ets_delay_us(50);
    if (!gpio_get_level(DHT11_PIN)) // 表示传感器拉低总线
    {
        data_flag = 2;
        // 等待总线被传感器拉高
        while ((!gpio_get_level(DHT11_PIN)) && data_flag++)
            ets_delay_us(10);
        data_flag = 2;
        // 等待总线被传感器拉低
        while ((gpio_get_level(DHT11_PIN)) && data_flag++)
            ets_delay_us(10);
        RH_H = read_one_byte();       // 读取第1字节，
        RH_L = read_one_byte();       // 读取第2字节，
        Temp_H = read_one_byte();     // 读取第3字节，
        Temp_L = read_one_byte();     // 读取第4字节，
        check_data = read_one_byte(); // 读取第5字节，
        gpio_init_parm(DHT11_PIN, GPIO_MODE_OUTPUT);
        gpio_set_level(DHT11_PIN, 1);
        // 判断校验和是否一致
        data_temp = Temp_H + Temp_L + RH_H + RH_L;
        if (data_temp == check_data)
        {
            // 返回温湿度
            *Humi = RH_H;
            *Humi_decimal = RH_L;
            *Temp = Temp_H;
            *Temp_decimal = Temp_L;
        }
        else
        {
            // 校验没通过
        }
    }
    else
    {
        // 读取失败
    }

    gpio_init_parm(DHT11_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT11_PIN, 1); // 输出
}
