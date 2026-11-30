----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 05.10.2026 11:27:47
-- Design Name: 
-- Module Name: WEB_Decoder - Behavioral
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

entity WEB_Decoder is
    Port ( n : in STD_LOGIC_VECTOR (1 downto 0);
           gate : in STD_LOGIC;
           mask : out STD_LOGIC_VECTOR (3 downto 0));
end WEB_Decoder;

architecture rtl of WEB_Decoder is
    signal decoded_mask : std_logic_vector(3 downto 0);
begin
    decoded_mask <= "0001" when n = "00" else
                    "0010" when n = "01" else
                    "0100" when n = "10" else
                    "1000";
            
    mask <= decoded_mask when gate = '1' else "0000";
    -- mask <= decoded_mask;
end rtl;
