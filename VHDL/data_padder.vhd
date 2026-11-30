----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 10/07/2026 11:11:24 AM
-- Design Name: 
-- Module Name: data_padder - Behavioral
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

entity data_padder is
    Port ( data : in STD_LOGIC_VECTOR (7 downto 0);
           padded : out STD_LOGIC_VECTOR (31 downto 0));
end data_padder;

architecture Behavioral of data_padder is

begin
    padded(31 downto 8) <= "00000000" & "00000000" & "00000000";
    padded(7 downto 0) <= data;

end Behavioral;

