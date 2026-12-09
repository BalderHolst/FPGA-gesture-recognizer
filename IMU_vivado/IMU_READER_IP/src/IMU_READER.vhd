--Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
--Copyright 2022-2026 Advanced Micro Devices, Inc. All Rights Reserved.
----------------------------------------------------------------------------------
--Tool Version: Vivado v.2026.1 (win64) Build 6511674 Tue Jun 16 11:02:23 MDT 2026
--Date        : Wed Dec  9 09:26:24 2026
--Host        : adam running 64-bit major release  (build 9200)
--Command     : generate_target IMU_READER.bd
--Design      : IMU_READER
--Purpose     : IP block netlist
----------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
library UNISIM;
use UNISIM.VCOMPONENTS.ALL;
entity IMU_READER is
  port (
    CS : out STD_LOGIC;
    MISO : in STD_LOGIC;
    MOSI : out STD_LOGIC;
    Output_1 : out STD_LOGIC;
    SCLK : out STD_LOGIC;
    acc_x : out STD_LOGIC_VECTOR ( 15 downto 0 );
    acc_y : out STD_LOGIC_VECTOR ( 15 downto 0 );
    acc_z : out STD_LOGIC_VECTOR ( 15 downto 0 );
    addr : out STD_LOGIC_VECTOR ( 31 downto 0 );
    clk : in STD_LOGIC;
    data_ready : out STD_LOGIC;
    en : in STD_LOGIC;
    gyro_x : out STD_LOGIC_VECTOR ( 15 downto 0 );
    gyro_y : out STD_LOGIC_VECTOR ( 15 downto 0 );
    gyro_z : out STD_LOGIC_VECTOR ( 15 downto 0 );
    rst : in STD_LOGIC;
    status_reg : out STD_LOGIC_VECTOR ( 7 downto 0 )
  );
  attribute CORE_GENERATION_INFO : string;
  attribute CORE_GENERATION_INFO of IMU_READER : entity is "IMU_READER,IP_Integrator,{x_ipVendor=xilinx.com,x_ipLibrary=BlockDiagram,x_ipName=IMU_READER,x_ipVersion=1.00.a,x_ipLanguage=VHDL}";
  attribute HW_HANDOFF : string;
  attribute HW_HANDOFF of IMU_READER : entity is "IMU_READER.hwdef";
end IMU_READER;

architecture STRUCTURE of IMU_READER is
  component IMU_READER_addr_counter_1_0 is
  port (
    clk : in STD_LOGIC;
    count : out STD_LOGIC_VECTOR ( 3 downto 0 )
  );
  end component IMU_READER_addr_counter_1_0;
  component IMU_READER_Addr_ctrl_0_0 is
  port (
    clk : in STD_LOGIC;
    addr : in STD_LOGIC_VECTOR ( 3 downto 0 );
    dout : out STD_LOGIC_VECTOR ( 7 downto 0 )
  );
  end component IMU_READER_Addr_ctrl_0_0;
  component IMU_READER_addr_padder_0_0 is
  port (
    addr : in STD_LOGIC_VECTOR ( 3 downto 0 );
    full_addr : out STD_LOGIC_VECTOR ( 31 downto 0 )
  );
  end component IMU_READER_addr_padder_0_0;
  component IMU_READER_clk_divider_0_0 is
  port (
    clk : in STD_LOGIC;
    rst : in STD_LOGIC;
    clk_div : out STD_LOGIC
  );
  end component IMU_READER_clk_divider_0_0;
  component IMU_READER_CTRL_0_0 is
  port (
    clk : in STD_LOGIC;
    rst : in STD_LOGIC;
    en : in STD_LOGIC;
    addr1 : in STD_LOGIC_VECTOR ( 7 downto 0 );
    data1 : out STD_LOGIC_VECTOR ( 7 downto 0 );
    data_ready : out STD_LOGIC;
    cs : out STD_LOGIC;
    SCLK : out STD_LOGIC;
    MOSI : out STD_LOGIC;
    MISO : in STD_LOGIC;
    sample : in STD_LOGIC
  );
  end component IMU_READER_CTRL_0_0;
  component IMU_READER_sample_clk_divider_0_0 is
  port (
    clk : in STD_LOGIC;
    rst : in STD_LOGIC;
    clk_div : out STD_LOGIC
  );
  end component IMU_READER_sample_clk_divider_0_0;
  component IMU_READER_data_splitter_0_0 is
  port (
    idx : in STD_LOGIC_VECTOR ( 3 downto 0 );
    data : in STD_LOGIC_VECTOR ( 7 downto 0 );
    acc_x : out STD_LOGIC_VECTOR ( 15 downto 0 );
    acc_y : out STD_LOGIC_VECTOR ( 15 downto 0 );
    acc_z : out STD_LOGIC_VECTOR ( 15 downto 0 );
    gyro_x : out STD_LOGIC_VECTOR ( 15 downto 0 );
    gyro_y : out STD_LOGIC_VECTOR ( 15 downto 0 );
    gyro_z : out STD_LOGIC_VECTOR ( 15 downto 0 );
    status_reg : out STD_LOGIC_VECTOR ( 7 downto 0 );
    data_ready : in STD_LOGIC
  );
  end component IMU_READER_data_splitter_0_0;
  component IMU_READER_clk_divider_IMU_reg_0_0 is
  port (
    clk : in STD_LOGIC;
    rst : in STD_LOGIC;
    clk_div : out STD_LOGIC
  );
  end component IMU_READER_clk_divider_IMU_reg_0_0;
  component IMU_READER_counter_0_0 is
  port (
    clk : in STD_LOGIC;
    trigger : in STD_LOGIC;
    pulse : out STD_LOGIC
  );
  end component IMU_READER_counter_0_0;
  component IMU_READER_falling_edge_detector_0_0 is
  port (
    Input_1 : in STD_LOGIC;
    Output_1 : out STD_LOGIC;
    clk : in STD_LOGIC
  );
  end component IMU_READER_falling_edge_detector_0_0;
  signal Addr_ctrl_0_dout : STD_LOGIC_VECTOR ( 7 downto 0 );
  signal CTRL_0_data1 : STD_LOGIC_VECTOR ( 7 downto 0 );
  signal addr_counter_1_count : STD_LOGIC_VECTOR ( 3 downto 0 );
  signal clk_divider_0_clk_div : STD_LOGIC;
  signal clk_divider_IMU_reg_0_clk_div : STD_LOGIC;
  signal counter_0_pulse : STD_LOGIC;
  signal \^data_ready\ : STD_LOGIC;
  signal sample_clk_divider_0_clk_div : STD_LOGIC;
  attribute X_INTERFACE_INFO : string;
  attribute X_INTERFACE_INFO of clk : signal is "xilinx.com:signal:clock:1.0 CLK.CLK CLK";
  attribute X_INTERFACE_PARAMETER : string;
  attribute X_INTERFACE_PARAMETER of clk : signal is "XIL_INTERFACENAME CLK.CLK, ASSOCIATED_RESET rst, CLK_DOMAIN IMU_READER_clk_0, FREQ_HZ 100000000, FREQ_TOLERANCE_HZ 0, INSERT_VIP 0, PHASE 0.0";
  attribute X_INTERFACE_INFO of rst : signal is "xilinx.com:signal:reset:1.0 RST.RST RST";
  attribute X_INTERFACE_PARAMETER of rst : signal is "XIL_INTERFACENAME RST.RST, INSERT_VIP 0, POLARITY ACTIVE_LOW";
begin
  data_ready <= \^data_ready\;
Addr_ctrl_0: component IMU_READER_Addr_ctrl_0_0
     port map (
      addr(3 downto 0) => addr_counter_1_count(3 downto 0),
      clk => clk,
      dout(7 downto 0) => Addr_ctrl_0_dout(7 downto 0)
    );
CTRL_0: component IMU_READER_CTRL_0_0
     port map (
      MISO => MISO,
      MOSI => MOSI,
      SCLK => SCLK,
      addr1(7 downto 0) => Addr_ctrl_0_dout(7 downto 0),
      clk => clk_divider_0_clk_div,
      cs => CS,
      data1(7 downto 0) => CTRL_0_data1(7 downto 0),
      data_ready => \^data_ready\,
      en => en,
      rst => rst,
      sample => counter_0_pulse
    );
addr_counter_1: component IMU_READER_addr_counter_1_0
     port map (
      clk => \^data_ready\,
      count(3 downto 0) => addr_counter_1_count(3 downto 0)
    );
addr_padder_0: component IMU_READER_addr_padder_0_0
     port map (
      addr(3 downto 0) => addr_counter_1_count(3 downto 0),
      full_addr(31 downto 0) => addr(31 downto 0)
    );
clk_divider_0: component IMU_READER_clk_divider_0_0
     port map (
      clk => clk,
      clk_div => clk_divider_0_clk_div,
      rst => rst
    );
clk_divider_IMU_reg_0: component IMU_READER_clk_divider_IMU_reg_0_0
     port map (
      clk => clk_divider_0_clk_div,
      clk_div => clk_divider_IMU_reg_0_clk_div,
      rst => rst
    );
counter_0: component IMU_READER_counter_0_0
     port map (
      clk => clk_divider_IMU_reg_0_clk_div,
      pulse => counter_0_pulse,
      trigger => sample_clk_divider_0_clk_div
    );
data_splitter_0: component IMU_READER_data_splitter_0_0
     port map (
      acc_x(15 downto 0) => acc_x(15 downto 0),
      acc_y(15 downto 0) => acc_y(15 downto 0),
      acc_z(15 downto 0) => acc_z(15 downto 0),
      data(7 downto 0) => CTRL_0_data1(7 downto 0),
      data_ready => \^data_ready\,
      gyro_x(15 downto 0) => gyro_x(15 downto 0),
      gyro_y(15 downto 0) => gyro_y(15 downto 0),
      gyro_z(15 downto 0) => gyro_z(15 downto 0),
      idx(3 downto 0) => addr_counter_1_count(3 downto 0),
      status_reg(7 downto 0) => status_reg(7 downto 0)
    );
falling_edge_detector_0: component IMU_READER_falling_edge_detector_0_0
     port map (
      Input_1 => sample_clk_divider_0_clk_div,
      Output_1 => Output_1,
      clk => clk
    );
sample_clk_divider_0: component IMU_READER_sample_clk_divider_0_0
     port map (
      clk => clk,
      clk_div => sample_clk_divider_0_clk_div,
      rst => rst
    );
end STRUCTURE;
