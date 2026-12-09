----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 03.12.2026 16:18:34
-- Design Name: 
-- Module Name: falling_edge_detector - Behavioral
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

entity falling_edge_detector is
    Port ( Input_1 : in STD_LOGIC;
           Output_1 : out STD_LOGIC;
           clk : in  STD_LOGIC);
end falling_edge_detector;

architecture Behavioral of falling_edge_detector is

signal prev : STD_LOGIC := '0';

begin

clocked : PROCESS(
      clk
   )
BEGIN
    IF (rising_edge(clk)) THEN
        IF (prev = '1' AND Input_1 = '0') THEN
            Output_1 <= '1';
        ELSE 
            Output_1 <= '0';    
        end if;
        
        prev <= Input_1;
    end if;

end process;
    
        
end Behavioral;
