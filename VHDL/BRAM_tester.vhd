----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 10/06/2026 04:27:13 PM
-- Design Name: 
-- Module Name: BRAM_tester - Behavioral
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
USE ieee.std_logic_arith.all;

-- Uncomment the following library declaration if using
-- arithmetic functions with Signed or Unsigned values
--use IEEE.NUMERIC_STD.ALL;

-- Uncomment the following library declaration if instantiating
-- any Xilinx leaf cells in this code.
--library UNISIM;
--use UNISIM.VComponents.all;

entity BRAM_tester is
    Port ( clk : in STD_LOGIC;
           addrb : out STD_LOGIC_VECTOR (31 downto 0);
           dinb : out STD_LOGIC_VECTOR (31 downto 0);
           enb : out STD_LOGIC;
           rstb : out STD_LOGIC;
           web : out STD_LOGIC_VECTOR (3 downto 0));
end BRAM_tester;

architecture Behavioral of BRAM_tester is
    signal count : unsigned (7 downto 0):= "00000000";
    signal slow_clk : std_logic := '0';
    signal data_count : unsigned (7 downto 0):= "00000000";
    signal addr_count : unsigned (1 downto 0) := "00";
begin
    
    --enb <= '0' when count < 10 else
    --       '0' when count > 150 else
    --       '1'; 
    enb <= '1';
    
    web <= "1111";
    rstb <= '0';
    
    addrb(31 downto 8) <= (others => '0');
    addrb(7 downto 0) <= "0000" & std_logic_vector(addr_count) & "00";
    dinb(31 downto 8) <= x"AABBCC";
    dinb(7 downto 0) <= std_logic_vector(data_count);
    
    counter : process (clk)
    begin
        if rising_edge(clk) then
            if (count = 0) then
                slow_clk <= not slow_clk;
            end if;
            
            
            
            count <= count + 1;
        end if;
    end process counter;
    
    data_counter : process (slow_clk)
    begin
        if rising_edge(slow_clk) then
            if (data_count = 100) then
                addr_count <= addr_count + 1;
            end if;
            data_count <= data_count + 1;
        end if;
    end process data_counter;

end Behavioral;



