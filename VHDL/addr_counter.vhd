----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 10/06/2026 10:57:43 PM
-- Design Name: 
-- Module Name: addr_counter - Behavioral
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
use IEEE.NUMERIC_STD.ALL;

-- Uncomment the following library declaration if instantiating
-- any Xilinx leaf cells in this code.
--library UNISIM;
--use UNISIM.VComponents.all;

entity addr_counter is
    Port ( 
        clk : in STD_LOGIC;
        count : out STD_LOGIC_VECTOR (3 downto 0) := "0000"
    );
end addr_counter;

architecture Behavioral of addr_counter is
    signal internal_count : unsigned(3 downto 0) := "0000";
begin
    
    inc : process(clk)
    begin
        if falling_edge(clk) then
            internal_count <= internal_count + 1;
        end if;
    end process inc;
    
    count <= std_logic_vector(internal_count);
    
    
end Behavioral;
