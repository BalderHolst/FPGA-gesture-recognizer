----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 01.12.2026 13:31:44
-- Design Name: 
-- Module Name: counter - Behavioral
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
use IEEE.NUMERIC_STD.ALL;

entity counter is
    Port ( clk     : in STD_LOGIC;
           trigger : in STD_LOGIC;
           pulse   : out STD_LOGIC);
end counter;

architecture Behavioral of counter is

    constant divisor : unsigned(15 downto 0) := x"0010";
    signal count_sig : unsigned(15 downto 0) := x"0010";
    signal trigger_prev : std_logic := '0';

begin

    process(clk)
    begin
        if falling_edge(clk) then

            trigger_prev <= trigger;

            if trigger_prev = '0' and trigger = '1' then
                count_sig <= (others => '0');

            elsif count_sig < divisor then
                count_sig <= count_sig + 1;

            end if;

        end if;
    end process;

    pulse <= clk when count_sig < divisor else '0';

end Behavioral;