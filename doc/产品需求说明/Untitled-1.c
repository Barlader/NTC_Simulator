void CheckFaultState(void)
{
    ...
    if (Get_UsbState() == USB_OUT)
    {
        if (g_bFirstInsertBattery)
        {
            return ;
        }

        ......
    }
}

if (g_bFirstInsertBattery)
{
    // Ignore NTC-related errors during the first battery insertion
    return;
}


void Exe_Standby(void)
{
    ...
    switch (eSysState)
    {
        case eStandby_Wakeup:
            
            if (!g_bFirstInsertBattery)
            {
                break;
            }

            ......
            break;
        default:
            break;
    }
}