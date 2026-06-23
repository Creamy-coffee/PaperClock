#include <Arduino.h>
#include "DEV_Config.h"
#include "EPD.h"
#include "GUI_Paint.h"
#include "stdlib.h"

#define ScreenWidth 800
#define ScreenHight 480

void setup() 
{
  DEV_Module_Init();
  EPD_7IN5B_V2_Init_old();
  EPD_7IN5B_V2_Clear_old();
  delay(500);
  uint8_t *BlackImage ,*ReadImage;
  BlackImage = (uint8_t *)malloc((ScreenWidth /8) *ScreenHight);
  ReadImage = (uint8_t *)malloc((ScreenWidth /8) *ScreenHight);
  Paint_NewImage(BlackImage, ScreenWidth, ScreenHight,0, WHITE); 
  Paint_NewImage(ReadImage, ScreenWidth, ScreenHight,0, WHITE);
  
  Paint_SelectImage(BlackImage);
  Paint_Clear(WHITE);

  Paint_SelectImage(ReadImage);
  Paint_Clear(WHITE);

  EPD_7IN5B_V2_Display_old(BlackImage,ReadImage);
  delay(200);
  
  Paint_SelectImage(BlackImage);
  Paint_Clear(WHITE);

  Paint_DrawString_EN(10, 0, "Hello world", &Font16, WHITE, BLACK);
  Paint_DrawString_EN(10, 20, "7.5inch e-Paper", &Font12, WHITE, BLACK);
  Paint_DrawString_CN(130, 20, "微软电子", &Font24CN, 0x00, 0XFF);
  EPD_7IN5B_V2_Display_old(BlackImage,ReadImage);
  delay(200);
  EPD_7IN5B_V2_Sleep_old();

  free(BlackImage);
  free(ReadImage);

}

void loop() {

}
