library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity fixed_point_converter is
    Port (
        clk          : in STD_LOGIC;
        rst          : in STD_LOGIC;
        data_valid   : in STD_LOGIC;
        data_in      : in STD_LOGIC_VECTOR(15 downto 0);
        data_out     : out STD_LOGIC_VECTOR(31 downto 0);
        output_valid : out STD_LOGIC
    );

    attribute X_INTERFACE_INFO : string;
    attribute X_INTERFACE_INFO of rst : signal is
        "xilinx.com:signal:reset:1.0 rst RST";
    attribute X_INTERFACE_PARAMETER : string;
    attribute X_INTERFACE_PARAMETER of rst : signal is
        "XIL_INTERFACENAME rst, POLARITY ACTIVE_HIGH";
end fixed_point_converter;

architecture Behavioral of fixed_point_converter is

    -- Fractional bits
    constant DATA_FRAC : integer := 15;

begin

    process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                data_out     <= (others => '0');
                output_valid <= '0';

            else

                output_valid <= '0';

                if data_valid = '1' then

                    -- Convert input to fixed-point
                    data_out <= std_logic_vector(
                        shift_left(
                            resize(signed(data_in),32),
                            DATA_FRAC
                        )
                    );

                    output_valid <= '1';

                end if;

            end if;

        end if;

    end process;

end Behavioral;