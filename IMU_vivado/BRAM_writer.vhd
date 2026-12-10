----------------------------------------------------------------------------------
-- Company: 
-- Engineer: 
-- 
-- Create Date: 07.12.2026 11:16:14
-- Design Name: 
-- Module Name: BRAM_writer - Behavioral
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

entity BRAM_writer is
    Port (
        clk : in STD_LOGIC;
        rst : in STD_LOGIC;

        -- Valid signals
        valid_acc_x  : in STD_LOGIC;
        valid_acc_y  : in STD_LOGIC;
        valid_acc_z  : in STD_LOGIC;

        valid_gyro_x : in STD_LOGIC;
        valid_gyro_y : in STD_LOGIC;
        valid_gyro_z : in STD_LOGIC;

        -- Filtered IMU measurements
        acc_x  : in STD_LOGIC_VECTOR(31 downto 0);
        acc_y  : in STD_LOGIC_VECTOR(31 downto 0);
        acc_z  : in STD_LOGIC_VECTOR(31 downto 0);

        gyro_x : in STD_LOGIC_VECTOR(31 downto 0);
        gyro_y : in STD_LOGIC_VECTOR(31 downto 0);
        gyro_z : in STD_LOGIC_VECTOR(31 downto 0);

        -- BRAM interface
        addr     : out STD_LOGIC_VECTOR(31 downto 0);
        data_out : out STD_LOGIC_VECTOR(31 downto 0);
        enb      : out STD_LOGIC
    );
end BRAM_writer;

architecture Behavioral of BRAM_writer is

    type state_type is (
        IDLE, S1, S2, S3, S4, S5, S6
    );

    signal state : state_type := IDLE;

    -- Data registers
    signal acc_x_reg  : STD_LOGIC_VECTOR(31 downto 0);
    signal acc_y_reg  : STD_LOGIC_VECTOR(31 downto 0);
    signal acc_z_reg  : STD_LOGIC_VECTOR(31 downto 0);

    signal gyro_x_reg : STD_LOGIC_VECTOR(31 downto 0);
    signal gyro_y_reg : STD_LOGIC_VECTOR(31 downto 0);
    signal gyro_z_reg : STD_LOGIC_VECTOR(31 downto 0);

    -- Valid registers
    signal valid_acc_x_reg  : STD_LOGIC := '0';
    signal valid_acc_y_reg  : STD_LOGIC := '0';
    signal valid_acc_z_reg  : STD_LOGIC := '0';

    signal valid_gyro_x_reg : STD_LOGIC := '0';
    signal valid_gyro_y_reg : STD_LOGIC := '0';
    signal valid_gyro_z_reg : STD_LOGIC := '0';

begin

    ----------------------------------------
    -- State machine and data registers
    ----------------------------------------

    process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                state <= IDLE;

                acc_x_reg  <= (others => '0');
                acc_y_reg  <= (others => '0');
                acc_z_reg  <= (others => '0');

                gyro_x_reg <= (others => '0');
                gyro_y_reg <= (others => '0');
                gyro_z_reg <= (others => '0');

                valid_acc_x_reg  <= '0';
                valid_acc_y_reg  <= '0';
                valid_acc_z_reg  <= '0';

                valid_gyro_x_reg <= '0';
                valid_gyro_y_reg <= '0';
                valid_gyro_z_reg <= '0';

            else

                --------------------------------
                -- State machine
                --------------------------------

                case state is

                    when IDLE =>

                        if valid_acc_x_reg = '1' or
                           valid_acc_y_reg = '1' or
                           valid_acc_z_reg = '1' or
                           valid_gyro_x_reg = '1' or
                           valid_gyro_y_reg = '1' or
                           valid_gyro_z_reg = '1' then

                            state <= S1;

                        end if;

                    when S1 =>

                        if valid_acc_x_reg = '1' then
                            valid_acc_x_reg <= '0';
                            state <= S2;
                        end if;

                    when S2 =>

                        if valid_acc_y_reg = '1' then
                            valid_acc_y_reg <= '0';
                            state <= S3;
                        end if;

                    when S3 =>

                        if valid_acc_z_reg = '1' then
                            valid_acc_z_reg <= '0';
                            state <= S4;
                        end if;

                    when S4 =>

                        if valid_gyro_x_reg = '1' then
                            valid_gyro_x_reg <= '0';
                            state <= S5;
                        end if;

                    when S5 =>

                        if valid_gyro_y_reg = '1' then
                            valid_gyro_y_reg <= '0';
                            state <= S6;
                        end if;

                    when S6 =>

                        if valid_gyro_z_reg = '1' then
                            valid_gyro_z_reg <= '0';
                            state <= IDLE;
                        end if;

                end case;

                --------------------------------
                -- Capture valid measurements
                --------------------------------

                if valid_acc_x = '1' then
                    acc_x_reg <= acc_x;
                    valid_acc_x_reg <= '1';
                end if;

                if valid_acc_y = '1' then
                    acc_y_reg <= acc_y;
                    valid_acc_y_reg <= '1';
                end if;

                if valid_acc_z = '1' then
                    acc_z_reg <= acc_z;
                    valid_acc_z_reg <= '1';
                end if;

                if valid_gyro_x = '1' then
                    gyro_x_reg <= gyro_x;
                    valid_gyro_x_reg <= '1';
                end if;

                if valid_gyro_y = '1' then
                    gyro_y_reg <= gyro_y;
                    valid_gyro_y_reg <= '1';
                end if;

                if valid_gyro_z = '1' then
                    gyro_z_reg <= gyro_z;
                    valid_gyro_z_reg <= '1';
                end if;

            end if;

        end if;

    end process;

    ----------------------------------------
    -- BRAM output logic
    ----------------------------------------

    process(state, rst,
            acc_x_reg, acc_y_reg, acc_z_reg,
            gyro_x_reg, gyro_y_reg, gyro_z_reg,
            valid_acc_x_reg,
            valid_acc_y_reg,
            valid_acc_z_reg,
            valid_gyro_x_reg,
            valid_gyro_y_reg,
            valid_gyro_z_reg)
    begin

        -- Default values
        enb      <= '0';
        addr     <= (others => '0');
        data_out <= (others => '0');

        if rst = '0' then

            case state is

                when IDLE =>
                    enb <= '0';

                when S1 =>

                    if valid_acc_x_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(32,32));
                        data_out <= acc_x_reg;
                        enb <= '1';
                    end if;

                when S2 =>

                    if valid_acc_y_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(36,32));
                        data_out <= acc_y_reg;
                        enb <= '1';
                    end if;

                when S3 =>

                    if valid_acc_z_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(40,32));
                        data_out <= acc_z_reg;
                        enb <= '1';
                    end if;

                when S4 =>

                    if valid_gyro_x_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(44,32));
                        data_out <= gyro_x_reg;
                        enb <= '1';
                    end if;

                when S5 =>

                    if valid_gyro_y_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(48,32));
                        data_out <= gyro_y_reg;
                        enb <= '1';
                    end if;

                when S6 =>

                    if valid_gyro_z_reg = '1' then
                        addr <= std_logic_vector(
                            to_unsigned(52,32));
                        data_out <= gyro_z_reg;
                        enb <= '1';
                    end if;

            end case;

        end if;

    end process;

end Behavioral;
