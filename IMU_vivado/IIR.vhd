library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity IIR_filter is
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
end IIR_filter;

architecture Behavioral of IIR_filter is

    -- Fixed-point coefficients: 2nd-order Butterworth low-pass, 8 Hz at 104 Hz
    constant B0 : signed(17 downto 0) :=
        to_signed(2825,18);

    constant B1 : signed(17 downto 0) :=
        to_signed(5650,18);

    constant B2 : signed(17 downto 0) :=
        to_signed(2825,18);

    constant A1 : signed(17 downto 0) :=
        to_signed(-87353,18);

    constant A2 : signed(17 downto 0) :=
        to_signed(33118,18);

    -- Fractional bits
    constant COEFF_FRAC : integer := 16;
    constant DATA_FRAC  : integer := 15;

    -- FSM states
    type state_type is (
        IDLE, S1, S2, S3, S4, S5, S6, S7
    );

    signal state : state_type := IDLE;

    -- Input samples
    signal x0, x1, x2 : signed(31 downto 0)
        := (others => '0');

    -- Output samples
    signal y0, y1, y2 : signed(31 downto 0)
        := (others => '0');

    -- Multiplication registers
    signal m0, m1, m2, m3, m4 :
        signed(52 downto 0) := (others => '0');

    -- Partial sum registers
    signal sum1, sum2, sum3 :
        signed(52 downto 0) := (others => '0');

    -- Accumulator and scaled result
    signal acc, scaled :
        signed(52 downto 0) := (others => '0');

begin

    process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                state <= IDLE;

                x0 <= (others => '0');
                x1 <= (others => '0');
                x2 <= (others => '0');

                y0 <= (others => '0');
                y1 <= (others => '0');
                y2 <= (others => '0');

                m0 <= (others => '0');
                m1 <= (others => '0');
                m2 <= (others => '0');
                m3 <= (others => '0');
                m4 <= (others => '0');

                sum1 <= (others => '0');
                sum2 <= (others => '0');
                sum3 <= (others => '0');

                acc    <= (others => '0');
                scaled <= (others => '0');

                data_out     <= (others => '0');
                output_valid <= '0';

            else

                output_valid <= '0';

                case state is

                    --------------------------------
                    -- Wait for new input
                    --------------------------------

                    when IDLE =>

                        if data_valid = '1' then

                            x0 <= shift_left(
                                resize(signed(data_in),32),
                                DATA_FRAC
                            );

                            state <= S1;

                        end if;

                    --------------------------------
                    -- Multiplications
                    --------------------------------

                    when S1 =>

                        m0 <= resize(B0*x0,53);
                        m1 <= resize(B1*x1,53);
                        m2 <= resize(B2*x2,53);
                        m3 <= resize(A1*y1,53);
                        m4 <= resize(A2*y2,53);

                        state <= S2;

                    --------------------------------
                    -- Partial sums
                    --------------------------------

                    when S2 =>

                        sum1 <= m0 + m1;
                        sum2 <= m3 + m4;

                        state <= S3;

                    --------------------------------
                    -- Combine feedforward terms
                    --------------------------------

                    when S3 =>

                        sum3 <= sum1 + m2;

                        state <= S4;

                    --------------------------------
                    -- Final difference equation
                    --------------------------------

                    when S4 =>

                        acc <= sum3 - sum2;

                        state <= S5;

                    --------------------------------
                    -- Remove coefficient scaling
                    --------------------------------

                    when S5 =>

                        scaled <= shift_right(
                            acc, COEFF_FRAC
                        );

                        state <= S6;

                    --------------------------------
                    -- Saturation
                    --------------------------------

                    when S6 =>

                        if scaled >
                            to_signed(2147483647,53) then

                            y0 <= to_signed(2147483647,32);

                        elsif scaled <
                            to_signed(-2147483647-1,53) then

                            y0 <= to_signed(-2147483647-1,32);

                        else

                            y0 <= resize(scaled,32);

                        end if;

                        state <= S7;

                    --------------------------------
                    -- Update history and output
                    --------------------------------

                    when S7 =>

                        -- Input history
                        x2 <= x1;
                        x1 <= x0;

                        -- Output history
                        y2 <= y1;
                        y1 <= y0;

                        -- Filter output
                        data_out <= std_logic_vector(y0);

                        output_valid <= '1';

                        state <= IDLE;

                end case;

            end if;

        end if;

    end process;

end Behavioral;
