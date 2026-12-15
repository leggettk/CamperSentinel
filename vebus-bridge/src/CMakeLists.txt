
idf_component_register(
    SRCS
        "main.cpp"
        "VEBusProtocol.cpp"
        "USBHost.cpp"
        "MK3Transport.cpp"
        "VEBusMonitor.cpp"

    INCLUDE_DIRS
        "../include"

    REQUIRES
        usb
        usb_host_cdc_acm
        usb_host_ftdi_vcp
)
