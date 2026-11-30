----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 06.10.2026 13:14:01
-- Design Name: 
-- Module Name: addr_padder - Behavioral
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

entity addr_padder is
    Port ( addr : in STD_LOGIC_VECTOR (3 downto 0);
           full_addr : out STD_LOGIC_VECTOR (31 downto 0));
end addr_padder;

architecture Behavioral of addr_padder is

begin
    full_addr <= "00000000" & "00000000" & "00000000" & "00" & addr & "00";

end Behavioral;
