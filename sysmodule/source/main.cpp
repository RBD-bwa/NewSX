    void __appInit(void) {
        smInitialize();
        fsInitialize();
        fsdevMountSdmc();
        nifmInitialize(NifmServiceType_User);

        static const SocketInitConfig sockCfg = {
            .tcp_tx_buf_size     = 0x8000,
            .tcp_rx_buf_size     = 0x10000,
            .tcp_tx_buf_max_size = 0x10000,
            .tcp_rx_buf_max_size = 0x20000,
            .udp_tx_buf_size     = 0x2400,
            .udp_rx_buf_size     = 0xA500,
            .sb_efficiency       = 1,
            .num_bsd_sessions    = 1,
            .bsd_service_type    = BsdServiceType_User,
        };
        socketInitialize(&sockCfg);
        hidInitialize();
        hidsysInitialize();
    }

    void __appExit(void) {
        hidsysExit();
        hidExit();
        socketExit();
        nifmExit();
        fsdevUnmountAll();
        fsExit();
        smExit();
    }
