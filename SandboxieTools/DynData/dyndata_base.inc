//
// dyndata_base.inc - baseline dynamic-offset table.
//
// A verbatim copy of the body of Dyndata_InitDefault from
// Sandboxie/core/drv/dyn_data.c (the hand-maintained, human-verified
// table).  SandboxieTools/DynData reads this as its starting point and
// writes dyndata_offsets.inc as a surgical update of it, so the two can
// be diffed to see exactly which offsets changed.  Do not reformat.
//

#ifdef _M_ARM64

#define DATA_COUNT 3

    INIT_DATA(IMAGE_FILE_MACHINE_ARM64, DATA_COUNT)

    BEGIN_DATA

    // 22000+ - ... // W11 - ...
    Data->OsBuild_max = WIN11_LATEST;
    Data->OsBuild_min = SVR2025;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x518;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x1E0;
    Data->MitigationFlags_offset = 0x810;
    Data->SignatureLevel_offset = 0x6B8;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    // 22000+ - ... // W11 - ...
    Data->OsBuild_max = 26020;
    Data->OsBuild_min = WIN11_FIRST;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x518;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x418;
    Data->MitigationFlags_offset = 0xA90;
    Data->SignatureLevel_offset = 0x938;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    // 18980+ - ... / W10 20H1 - W10 20H1
    Data->OsBuild_max = WIN10_LATEST;
    Data->OsBuild_min = 18980;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x4C8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x418;
    Data->MitigationFlags_offset = 0xA90;
    Data->SignatureLevel_offset = 0x938;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    END_DATA

#elif _WIN64

#define DATA_COUNT 20

    INIT_DATA(IMAGE_FILE_MACHINE_AMD64, DATA_COUNT)

    BEGIN_DATA

    // Server2025 / >= 26040
    Data->OsBuild_max = WIN11_LATEST;
    Data->OsBuild_min = SVR2025;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x538;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x1F0;
    Data->MitigationFlags_offset = 0x750;
    Data->SignatureLevel_offset = 0x5F8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    // >= 20348  & <= 26020
    Data->OsBuild_max = 26020;
    Data->OsBuild_min = SVR2022;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x4f8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x460;
    Data->MitigationFlags_offset = 0x9d0;
    Data->SignatureLevel_offset = 0x878;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    // >= 19013 & <= 19045
    Data->OsBuild_max = WIN10_LATEST;
    Data->OsBuild_min = 19013;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x4a8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x460;
    Data->MitigationFlags_offset = 0x9d0;
    Data->SignatureLevel_offset = 0x878;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 18980 & <= 19008
    Data->OsBuild_max = 19008;
    Data->OsBuild_min = 18980;

    Data->Clipboard_offset = 0x80;

    Data->ImpersonationData_offset = 0x4a8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x460;
    Data->MitigationFlags_offset = 0x9d0;
    Data->SignatureLevel_offset = 0x879;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 18885 & <= 18975 / Windows 10 RS7 FR
    Data->OsBuild_max = 18975;
    Data->OsBuild_min = 18885;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x688;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x318;
    Data->MitigationFlags_offset = 0x890;
    Data->SignatureLevel_offset = 0x738;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 18836 & <= 18875 / Windows 10 May 2019 Update
    Data->OsBuild_max = 18875;
    Data->OsBuild_min = 18836;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x688;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x308;
    Data->MitigationFlags_offset = 0x850;
    Data->SignatureLevel_offset = 0x6f8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 18312 & <= 18363 / Windows 10 May 2019 Update
    Data->OsBuild_max = 18363;
    Data->OsBuild_min = 18312;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x678;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x308;
    Data->MitigationFlags_offset = 0x850;
    Data->SignatureLevel_offset = 0x6f8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 18290 & <= 18309 / Windows 10 RS6 FR
    Data->OsBuild_max = 18309;
    Data->OsBuild_min = 18290;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x670;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x308;
    Data->MitigationFlags_offset = 0x828;
    Data->SignatureLevel_offset = 0x6d0;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 17661 & <= 18282 / Windows 10 RS5 FR
    Data->OsBuild_max = 18282;
    Data->OsBuild_min = 17661;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x668;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x300;
    Data->MitigationFlags_offset = 0x820;
    Data->SignatureLevel_offset = 0x6c8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 16241 & <= 17655 / Flags4_offset in Windows 10 FCU
    Data->OsBuild_max = 17655;
    Data->OsBuild_min = 16241;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x668;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x300;
    Data->MitigationFlags_offset = 0x828; 
    Data->SignatureLevel_offset = 0x6c8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 15042 & <= 16237 / Windows 10,  64-bit
    Data->OsBuild_max = 16237;
    Data->OsBuild_min = 15042;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x668;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x300;  
    Data->SignatureLevel_offset = 0x6c8;
    Data->MitigationFlags_offset = 0x6cc;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 15031 & <= 15031 / Windows 10 Fast Ring build 14965+,  64-bit
    Data->OsBuild_max = 15031;
    Data->OsBuild_min = 15031;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x668;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x308;  
    Data->SignatureLevel_offset = 0x6d0;
    Data->MitigationFlags_offset = 0;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 14965 & <=  15025 / Windows 10 Fast Ring build 14965+,  64-bit
    Data->OsBuild_max = 15025;
    Data->OsBuild_min = 14965;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x660;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x308;  
    Data->SignatureLevel_offset = 0x6d0;
    Data->MitigationFlags_offset = 0;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 14316 & <= 14959 / Windows 10,  64-bit
    Data->OsBuild_max = 14959;
    Data->OsBuild_min = 14316;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x660;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x300;  
    Data->SignatureLevel_offset = 0x6c8;
    Data->MitigationFlags_offset = 0x6cc;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // >= 10240 & <= 14295 / Windows 10,  64-bit
    Data->OsBuild_max = 14295;
    Data->OsBuild_min = WIN10_FIRST;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x658;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x300;  
    Data->SignatureLevel_offset = 0x6c8;
    Data->MitigationFlags_offset = 0x6cc;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W8.1
    Data->OsBuild_max = WIN8_1;
    Data->OsBuild_min = WIN8_1;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x650;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x2F8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W8
    Data->OsBuild_max = WIN8;
    Data->OsBuild_min = WIN8;

    Data->Clipboard_offset = 0x60;

    Data->ImpersonationData_offset = 0x3C8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0xA0;
    Data->UserAndGroups_offset = 0x98;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = 0x2F8;

    Data->TrapFrame_offset = 0x90;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W7
    Data->OsBuild_max = WIN7SP1;
    Data->OsBuild_min = WIN7;

    Data->Clipboard_offset = 0x58;

    Data->ImpersonationData_offset = 0x3E0;

    Data->RestrictedSidCount_offset = 0x7C;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x90;

    Data->Flags2_offset = 0x43C;

    Data->TrapFrame_offset = 0x1d8;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // Vista
    Data->OsBuild_max = WINVISTA;
    Data->OsBuild_min = WINVISTA;

    Data->Clipboard_offset = 0x58;

    Data->ImpersonationData_offset = 0x3B0;

    Data->RestrictedSidCount_offset = 0x7C;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x90;

    Data->Flags2_offset = 0x36C;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // XP
    Data->OsBuild_max = WINXP;
    Data->OsBuild_min = WINXP;

    Data->Clipboard_offset = 0x58;

    Data->ImpersonationData_offset = 0;

    Data->RestrictedSidCount_offset = 0x7C;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x90;

    Data->Flags2_offset = 0x36C;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    END_DATA
        
#else ! _WIN64

#define DATA_COUNT 11

    INIT_DATA(IMAGE_FILE_MACHINE_I386, DATA_COUNT)

    BEGIN_DATA

    // 18980+ - ... / W10 20H1
    Data->OsBuild_max = WIN10_LATEST;
    Data->OsBuild_min = 18980;

    Data->Clipboard_offset = 0x40;

    Data->ImpersonationData_offset = 0x2c8;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;
    Data->SignatureLevel_offset = -1;
    Data->MitigationFlags_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // 18312+ - 18975 / W10 19H1 - W10 20H1
    Data->OsBuild_max = 18975;
    Data->OsBuild_min = 18312;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x3A0;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;
    Data->SignatureLevel_offset = -1;
    Data->MitigationFlags_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // 16237+ - 18309 / W10 RS2 - W10 19H1
    Data->OsBuild_max = 18309;
    Data->OsBuild_min = 16241;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x398;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;
    Data->SignatureLevel_offset = -1;
    Data->MitigationFlags_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // 14965+ - 16237 / W10 RS2 - W10 19H1
    Data->OsBuild_max = 16237;
    Data->OsBuild_min = 14965;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x398;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;
    Data->MitigationFlags_offset = -1;
    Data->SignatureLevel_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // 10240+ - 14959 / W10 - W10 RS2
    Data->OsBuild_max = 14959;
    Data->OsBuild_min = WIN10_FIRST;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x390;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;
    Data->MitigationFlags_offset = -1;
    Data->SignatureLevel_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W8.1
    Data->OsBuild_max = WIN8_1;
    Data->OsBuild_min = WIN8_1;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x380;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W8
    Data->OsBuild_max = WIN8;
    Data->OsBuild_min = WIN8;

    Data->Clipboard_offset = 0x30;

    Data->ImpersonationData_offset = 0x230;

    Data->RestrictedSidCount_offset = 0x80;
    Data->RestrictedSids_offset = 0x98;
    Data->UserAndGroups_offset = 0x94;
    Data->UserAndGroupCount_offset = 0x7c;

    Data->Flags2_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // W7
    Data->OsBuild_max = WIN7SP1;
    Data->OsBuild_min = WIN7;

    Data->Clipboard_offset = 0x2c;

    Data->ImpersonationData_offset = 0x248;

    Data->RestrictedSidCount_offset = 0x7C;
    Data->RestrictedSids_offset = 0x94;
    Data->UserAndGroups_offset = 0x90;

    Data->Flags2_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // Vista
    Data->OsBuild_max = WINVISTA;
    Data->OsBuild_min = WINVISTA;

    Data->Clipboard_offset = 0x2c;

    Data->ImpersonationData_offset = 0x228;

    Data->RestrictedSidCount_offset = 0x7C;
    Data->RestrictedSids_offset = 0x94;
    Data->UserAndGroups_offset = 0x90;

    Data->Flags2_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // Server 2003
    Data->OsBuild_max = 3790;
    Data->OsBuild_min = 3790;

    Data->Clipboard_offset = 0x2c;

    Data->ImpersonationData_offset = 0x204;

    Data->RestrictedSidCount_offset = 0x50;
    Data->RestrictedSids_offset = 0x6C;
    Data->UserAndGroups_offset = 0x68;

    Data->Flags2_offset = -1;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA
    
    // XP
    Data->OsBuild_max = WINXP;
    Data->OsBuild_min = WINXP;

    Data->Clipboard_offset = 0x2c;

    Data->ImpersonationData_offset = 0x20C;

    Data->RestrictedSidCount_offset = 0x50;
    Data->RestrictedSids_offset = 0x6C;
    Data->UserAndGroups_offset = 0x68;

    Data->Flags2_offset = 0x224;

    Data->ServiceTable_offset = -1;
    //

    NEXT_DATA

    END_DATA

#endif _WIN64
