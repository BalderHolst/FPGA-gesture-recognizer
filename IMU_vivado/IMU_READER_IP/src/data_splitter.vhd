----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 01.12.2026 11:02:28
-- Design Name: 
-- Module Name: data_splitter - Behavioral
-- Project Name: 
-- Target Devices: 
-- Tool Versions: 
-- Description: 
-- 
-- Dependencies: 
-- 
-- Revision:
-- Revision 0.01 - File Created
-- Additional Comments:
-- 
----------------------------------------------------------------------------------


library IEEE;
use IEEE.STD_LOGIC_1164.ALL;

-- Uncomment the following library declaration if using
-- arithmetic functions with Signed or Unsigned values
--use IEEE.NUMERIC_STD.ALL;

-- Uncomment the following library declaration if instantiating
-- any Xilinx leaf cells in this code.
--library UNISIM;
--use UNISIM.VComponents.all;

entity data_splitter is
    Port ( idx : in STD_LOGIC_vector(3 downto 0);
           data : in std_logic_vector(7 downto 0);
           acc_x : out STD_LOGIC_vector(15 downto 0);
           acc_y : out STD_LOGIC_vector(15 downto 0);
           acc_z : out STD_LOGIC_vector(15 downto 0);
           gyro_x : out STD_LOGIC_vector(15 downto 0);
           gyro_y : out STD_LOGIC_vector(15 downto 0);
           gyro_z : out STD_LOGIC_vector(15 downto 0);
           status_reg : out std_logic_vector(7 downto 0);
           data_ready : in STD_logic);
           
end data_splitter;

architecture Behavioral of data_splitter is
        signal acc_x1, acc_x2, acc_y1, acc_y2, acc_z1, acc_z2, gyro_x1, gyro_x2, gyro_y1, gyro_y2, gyro_z1, gyro_z2 :std_logic_vector(7 downto 0);
begin
idx_process : PROCESS(
            data_ready
            )

BEGIN
 IF (data_ready'EVENT AND data_ready = '0') THEN
    CASE idx IS
         WHEN "0000" =>
            status_reg <= data;
         WHEN "0001" =>
              acc_x1 <= data;
         WHEN "0010" =>
              acc_x2 <= data;
         WHEN "0011" =>
            acc_y1 <= data;
         WHEN "0100" =>
             acc_y2 <= data;
         WHEN "0101" =>
            acc_z1 <= data;
          WHEN "0110" =>
            acc_z2 <= data;
         WHEN "0111" =>
            gyro_x1 <= data;       
         WHEN "1000" =>
             gyro_x2 <= data;     
         WHEN "1001" =>
             gyro_y1 <= data;
         WHEN "1010" =>
             gyro_y2 <= data;
         WHEN "1011" =>
             gyro_z1 <= data;
         WHEN "1100" =>
             gyro_z2 <= data;
         WHEN OTHERS =>
            NULL;
     END CASE;
 END IF;
 
END process idx_process;

 acc_x <= acc_x2 & acc_x1;
 acc_y <= acc_y2 & acc_y1;
 acc_z <= acc_z2 & acc_z1;
 gyro_x <= gyro_x2 & gyro_x1;
 gyro_y <= gyro_y2 & gyro_y1;
 gyro_z <= gyro_z2 & gyro_z1;   
        
end Behavioral;

