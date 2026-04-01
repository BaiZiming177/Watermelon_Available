#include "drivers.h"
#include "lv_port_disp_template.h"
#include "lv_port_indev_template.h"
#include "game_ui.h"         
#include "bsp_arcade_ctrl.h" 

int main(void)
{
    sys_init(); 
    
    bsp_arcade_ctrl_init();
   
    lv_init();
    lv_port_disp_init();
    lv_port_indev_init();
    
    game_app_init();

    while(1){
        delay_us(2000);
        lv_timer_handler();
    }
}
