----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 05.10.2026 13:55:56
-- Design Name: 
-- Module Name: REVERSERIZER - Behavioral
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

library IEEE;
use IEEE.STD_LOGIC_1164.ALL;

entity REVERSERIZER is
    Port ( 
        ugly   : in  STD_LOGIC_VECTOR (31 downto 0);
        pretty : out STD_LOGIC_VECTOR (31 downto 0)
    );
end REVERSERIZER;

architecture Behavioral of REVERSERIZER is
begin

    process(ugly)
    begin
        for i in 0 to 31 loop
            pretty(i) <= ugly(31 - i);
        end loop;
    end process;

end Behavioral;