    // Radio token bypasses native stock/cap/indexing and reserves each real
    // device slot while the native catalog word stays empty. A zero native
    // cap makes accidental fallthrough fail this test immediately.
    selected = true;
    stock_limit = 0;
    at(stock_record.data(), 0x9c) = 214;
    eq::write_word(editor_soldier_data.data(), 0x54, 4);
    for(int i = 0; i < eq::device_count; ++i) {
        eq::write_word(editor_soldier_data.data(), eq::comm_offset, 0);
        const int before_refresh = refreshed;
        release_on(buttons[static_cast<std::size_t>(i)]);
        CHECK(eq::comm_reserved(editor_soldier_data.data(), i));
        CHECK(eq::read_device(editor_soldier_data.data(), i) == -1);
        CHECK(refreshed == before_refresh + 1);
    }
    eq::write_word(editor_soldier_data.data(), eq::comm_offset, 0);
    eq::write_word(editor_soldier_data.data(), 0x54, 3);
    const int before_rejected = refreshed;
    release_on(buttons[0]);
    CHECK(eq::comm_slot(editor_soldier_data.data()) == -1);
    CHECK(refreshed == before_rejected);
    // Dropping a real item in that occupied square removes the radio marker.
    eq::write_word(editor_soldier_data.data(), 0x54, 4);
    release_on(buttons[1]);
    CHECK(eq::comm_slot(editor_soldier_data.data()) == 1);
    at(stock_record.data(), 0x9c) = 0xd1;
    stock_limit = 12;
    release_on(buttons[1]);
    CHECK(eq::comm_slot(editor_soldier_data.data()) == -1);
    CHECK(eq::read_device(editor_soldier_data.data(), 1) == 0xd1);
    CHECK(eq::read_word(editor_soldier_data.data(), 0xb8) == 0x13572468u);

    // Module tokens must take the same virtual branch, never native stock.
    stock_limit=0;
    for(int token:{215,216,217,218}) {
        at(stock_record.data(),0x9c)=token;
        const int refresh_before=refreshed;
        release_on(buttons[2]);
        CHECK(eq::module_at(editor_soldier_data.data(),2)==static_cast<unsigned>(token-214));
        CHECK(eq::read_device(editor_soldier_data.data(),2)==-1);
        CHECK(refreshed==refresh_before+1);
    }
    at(stock_record.data(),0x9c)=0xd1;
    stock_limit=12;
    release_on(buttons[2]);
    CHECK(!eq::module_reserved(editor_soldier_data.data(),2));
    CHECK(eq::read_device(editor_soldier_data.data(),2)==0xd1);
